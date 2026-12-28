#include "midi_device_manager.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace deep303 {

// ---------------------------------------------------------------------------
// MidiRawQueue
// ---------------------------------------------------------------------------

bool MidiRawQueue::tryPush(const MidiRawMessage& msg) noexcept {
    const std::size_t head = head_.load(std::memory_order_relaxed);
    const std::size_t tail = tail_.load(std::memory_order_acquire);
    if (head - tail >= kCapacity) {
        return false;
    }
    slots_[head & kMask] = msg;
    head_.store(head + 1, std::memory_order_release);
    return true;
}

bool MidiRawQueue::tryPop(MidiRawMessage& out) noexcept {
    const std::size_t tail = tail_.load(std::memory_order_relaxed);
    const std::size_t head = head_.load(std::memory_order_acquire);
    if (tail == head) {
        return false;
    }
    out = slots_[tail & kMask];
    tail_.store(tail + 1, std::memory_order_release);
    return true;
}

bool MidiRawQueue::empty() const noexcept {
    return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire);
}

// ---------------------------------------------------------------------------
// Shared helpers
// ---------------------------------------------------------------------------

std::size_t MidiDeviceManager::messageLength(std::uint8_t status) noexcept {
    if (status < 0x80u) {
        return 0;
    }
    if (status <= 0xEFu) {
        const std::uint8_t kind = static_cast<std::uint8_t>(status & 0xF0u);
        return (kind == 0xC0u || kind == 0xD0u) ? 2u : 3u;
    }
    if (status >= 0xF8u) {
        return 1;  // system real-time
    }
    if (status == 0xF1u || status == 0xF3u) {
        return 2;  // MTC quarter frame, song select
    }
    if (status == 0xF2u) {
        return 3;  // song position pointer
    }
    if (status == 0xF6u) {
        return 1;  // tune request
    }
    return 0;  // SysEx start/end and undefined statuses
}

MidiDeviceManager::MidiDeviceManager() noexcept = default;

MidiDeviceManager::~MidiDeviceManager() {
    close();
}

std::size_t MidiDeviceManager::deviceCount() const noexcept {
    return count_;
}

std::string MidiDeviceManager::deviceName(std::size_t index) const {
    if (index >= count_) {
        return std::string();
    }
    return names_[index];
}

bool MidiDeviceManager::isOpen() const noexcept {
    return openIndex_ != kNoIndex;
}

std::size_t MidiDeviceManager::openIndex() const noexcept {
    return openIndex_;
}

MidiDeviceError MidiDeviceManager::lastError() const noexcept {
    return error_;
}

bool MidiDeviceManager::popRaw(MidiRawMessage& out) noexcept {
    return queue_.tryPop(out);
}

bool MidiDeviceManager::enqueueRaw(const MidiRawMessage& msg) noexcept {
    if (queue_.tryPush(msg)) {
        return true;
    }
    dropped_.fetch_add(1u, std::memory_order_relaxed);
    return false;
}

bool MidiDeviceManager::injectRaw(std::uint8_t status, std::uint8_t data1,
                                  std::uint8_t data2) noexcept {
    const std::size_t length = messageLength(status);
    if (length == 0) {
        return false;
    }
    MidiRawMessage msg;
    msg.status = status;
    msg.data1 = data1;
    msg.data2 = data2;
    msg.length = static_cast<std::uint8_t>(length);
    return enqueueRaw(msg);
}

std::uint32_t MidiDeviceManager::droppedMessages() const noexcept {
    return dropped_.load(std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// Platform implementation
// ---------------------------------------------------------------------------

#ifdef _WIN32

namespace {

// Driver callback. Runs on the WinMM MIDI thread; only forwards data into the
// lock-free queue owned by the manager passed through dwInstance.
void CALLBACK midiInCallback(HMIDIIN hMidiIn, UINT wMsg, DWORD_PTR dwInstance,
                             DWORD_PTR dwParam1, DWORD_PTR dwParam2) {
    (void)hMidiIn;
    (void)dwParam2;
    if (wMsg != MIM_DATA) {
        return;
    }
    auto* manager = reinterpret_cast<MidiDeviceManager*>(dwInstance);
    if (manager == nullptr) {
        return;
    }
    const auto word = static_cast<std::uint32_t>(dwParam1);
    MidiRawMessage msg;
    msg.status = static_cast<std::uint8_t>(word & 0xFFu);
    msg.data1 = static_cast<std::uint8_t>((word >> 8u) & 0xFFu);
    msg.data2 = static_cast<std::uint8_t>((word >> 16u) & 0xFFu);
    const std::size_t length = MidiDeviceManager::messageLength(msg.status);
    if (length == 0) {
        return;
    }
    msg.length = static_cast<std::uint8_t>(length);
    manager->enqueueRaw(msg);
}

MidiDeviceError mapMmError(MMRESULT rc) noexcept {
    if (rc == MIDIERR_NODEVICE) {
        return MidiDeviceError::NoDevice;
    }
    if (rc == MMSYSERR_NODRIVER) {
        return MidiDeviceError::NoDriver;
    }
    return MidiDeviceError::OpenFailed;
}

// Copies a driver-supplied ANSI name, replacing any non-printable or non-7-bit
// byte with '?'. Stops at the first terminator or at maxLen bytes.
std::string sanitizeAsciiName(const char* src, std::size_t maxLen) {
    std::string out;
    for (std::size_t i = 0; i < maxLen && src[i] != '\0'; ++i) {
        const auto c = static_cast<unsigned char>(src[i]);
        out.push_back((c >= 0x20u && c <= 0x7Eu) ? static_cast<char>(c) : '?');
    }
    return out;
}

}  // namespace

std::size_t MidiDeviceManager::refresh() {
    if (isOpen()) {
        return count_;
    }
    for (auto& name : names_) {
        name.clear();
    }
    count_ = 0;

    const UINT total = midiInGetNumDevs();
    if (total == 0) {
        error_ = MidiDeviceError::NoDevice;
        return 0;
    }

    const std::size_t limit = std::min<std::size_t>(total, kMaxDevices);
    const std::size_t nameLimit = std::min<std::size_t>(MAXPNAMELEN, kMaxNameLength);
    error_ = MidiDeviceError::None;
    for (std::size_t i = 0; i < limit; ++i) {
        MIDIINCAPSA caps{};
        const MMRESULT rc = midiInGetDevCapsA(static_cast<UINT_PTR>(i), &caps,
                                              static_cast<UINT>(sizeof(caps)));
        if (rc != MMSYSERR_NOERROR) {
            error_ = mapMmError(rc);
            continue;
        }
        names_[count_] = sanitizeAsciiName(caps.szPname, nameLimit);
        ++count_;
    }
    if (count_ == 0) {
        error_ = MidiDeviceError::NoDevice;
    }
    return count_;
}

bool MidiDeviceManager::open(std::size_t index) {
    if (index >= count_) {
        error_ = MidiDeviceError::InvalidIndex;
        return false;
    }
    close();

    HMIDIIN in = nullptr;
    const MMRESULT rc = midiInOpen(
        &in,
        static_cast<UINT>(index),
        reinterpret_cast<DWORD_PTR>(&midiInCallback),
        reinterpret_cast<DWORD_PTR>(this),
        CALLBACK_FUNCTION);
    if (rc != MMSYSERR_NOERROR || in == nullptr) {
        error_ = mapMmError(rc);
        return false;
    }

    const MMRESULT startRc = midiInStart(in);
    if (startRc != MMSYSERR_NOERROR) {
        midiInClose(in);
        error_ = mapMmError(startRc);
        return false;
    }

    handle_ = in;
    openIndex_ = index;
    error_ = MidiDeviceError::None;
    return true;
}

void MidiDeviceManager::close() noexcept {
    if (handle_ != nullptr) {
        HMIDIIN in = static_cast<HMIDIIN>(handle_);
        static_cast<void>(midiInStop(in));
        static_cast<void>(midiInReset(in));
        static_cast<void>(midiInClose(in));
        handle_ = nullptr;
    }
    openIndex_ = kNoIndex;
}

#else  // non-Windows test stub

namespace {

constexpr char kStubDeviceName[] = "Virtual MIDI In";

}  // namespace

std::size_t MidiDeviceManager::refresh() {
    if (isOpen()) {
        return count_;
    }
    for (auto& name : names_) {
        name.clear();
    }
    names_[0] = kStubDeviceName;
    count_ = 1;
    error_ = MidiDeviceError::None;
    return count_;
}

bool MidiDeviceManager::open(std::size_t index) {
    if (index >= count_) {
        error_ = MidiDeviceError::InvalidIndex;
        return false;
    }
    handle_ = nullptr;
    openIndex_ = index;
    error_ = MidiDeviceError::None;
    return true;
}

void MidiDeviceManager::close() noexcept {
    handle_ = nullptr;
    openIndex_ = kNoIndex;
}

#endif

}  // namespace deep303
