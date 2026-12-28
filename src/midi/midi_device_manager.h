#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace deep303 {

// One short MIDI message: status byte plus up to two data bytes.
struct MidiRawMessage {
    std::uint8_t status = 0;
    std::uint8_t data1 = 0;
    std::uint8_t data2 = 0;
    std::uint8_t length = 0;  // number of valid bytes, 1..3
};

// Reason for the most recent failed device operation.
enum class MidiDeviceError : std::uint8_t {
    None = 0,
    NoDriver,       // MMSYSERR_NODRIVER
    NoDevice,       // MIDIERR_NODEVICE
    InvalidIndex,
    OpenFailed
};

// Lock-free single-producer / single-consumer ring buffer of raw MIDI messages.
// The producer is the driver callback thread (or a test injector); the consumer
// is the GUI / audio-side poller. Storage is embedded, so no heap allocation
// occurs on push or pop. A full queue rejects new messages instead of blocking.
class MidiRawQueue {
public:
    static constexpr std::size_t kCapacity = 256;
    static_assert((kCapacity & (kCapacity - 1)) == 0,
                  "MidiRawQueue capacity must be a power of two");

    // Producer side. Returns false when the queue is full.
    bool tryPush(const MidiRawMessage& msg) noexcept;

    // Consumer side. Returns false when the queue is empty.
    bool tryPop(MidiRawMessage& out) noexcept;

    bool empty() const noexcept;

private:
    static constexpr std::size_t kMask = kCapacity - 1;

    alignas(64) std::atomic<std::size_t> head_{0};  // written by producer
    alignas(64) std::atomic<std::size_t> tail_{0};  // written by consumer
    std::array<MidiRawMessage, kCapacity> slots_{};
};

// Enumerates and opens MIDI input devices.
//
// On Windows the implementation uses WinMM (midiInGetNumDevs, midiInGetDevCapsA,
// midiInOpen with CALLBACK_FUNCTION, midiInStart). The driver callback forwards
// every short MIM_DATA message into the lock-free raw queue, which is drained
// with popRaw(). Device names are sanitized to 7-bit ASCII.
//
// On non-Windows hosts a test stub is compiled instead: it exposes a single
// virtual device named "Virtual MIDI In" and injectRaw() feeds the same queue,
// so the enumeration / decode path can be exercised headlessly.
//
// Threading: refresh(), open(), close() and deviceName() are called from one
// control thread. popRaw() is called from the consumer thread. injectRaw() and
// enqueueRaw() act as producers and must only be used while the device is
// closed or from the producer thread.
class MidiDeviceManager {
public:
    static constexpr std::size_t kMaxDevices = 16;
    static constexpr std::size_t kMaxNameLength = 32;
    static constexpr std::size_t kNoIndex = static_cast<std::size_t>(-1);

    MidiDeviceManager() noexcept;
    ~MidiDeviceManager();

    MidiDeviceManager(const MidiDeviceManager&) = delete;
    MidiDeviceManager& operator=(const MidiDeviceManager&) = delete;

    // Re-enumerates input devices. While a device is open the list is kept
    // unchanged and the current count is returned. Returns the device count.
    std::size_t refresh();

    std::size_t deviceCount() const noexcept;

    // 7-bit ASCII device name, or an empty string when index is out of range.
    std::string deviceName(std::size_t index) const;

    // Opens and starts the device at index. Closes any previously open device.
    bool open(std::size_t index);

    void close() noexcept;

    bool isOpen() const noexcept;

    // Index of the open device, or kNoIndex when closed.
    std::size_t openIndex() const noexcept;

    MidiDeviceError lastError() const noexcept;

    // Consumer side: pops the next raw message received from the device.
    bool popRaw(MidiRawMessage& out) noexcept;

    // Producer side: pushes a raw message. Returns false (and counts a drop)
    // when the queue is full.
    bool enqueueRaw(const MidiRawMessage& msg) noexcept;

    // Builds a message from raw bytes and enqueues it. Returns false when the
    // status byte is not a complete short message or the queue is full.
    bool injectRaw(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) noexcept;

    // Number of messages dropped because the queue was full.
    std::uint32_t droppedMessages() const noexcept;

    // Number of bytes in a short MIDI message with the given status byte.
    // Returns 0 for running-status data bytes, SysEx, and undefined statuses.
    static std::size_t messageLength(std::uint8_t status) noexcept;

private:
    std::array<std::string, kMaxDevices> names_{};
    std::size_t count_ = 0;
    std::size_t openIndex_ = kNoIndex;
    void* handle_ = nullptr;  // HMIDIIN on Windows, unused on the stub
    MidiDeviceError error_ = MidiDeviceError::None;
    MidiRawQueue queue_;
    std::atomic<std::uint32_t> dropped_{0};
};

}  // namespace deep303
