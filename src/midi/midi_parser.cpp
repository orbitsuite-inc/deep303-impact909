#include "midi_parser.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace deep303 {

namespace {

constexpr std::uint8_t kStatusNoteOff = 0x80u;
constexpr std::uint8_t kStatusNoteOn = 0x90u;
constexpr std::uint8_t kStatusControlChange = 0xB0u;
constexpr std::uint8_t kStatusProgramChange = 0xC0u;
constexpr std::uint8_t kStatusChannelPressure = 0xD0u;
constexpr std::uint8_t kStatusPitchBend = 0xE0u;
constexpr std::uint8_t kStatusMask = 0xF0u;
constexpr std::uint8_t kChannelMask = 0x0Fu;

constexpr std::uint8_t kRealTimeClock = 0xF8u;
constexpr std::uint8_t kRealTimeStart = 0xFAu;
constexpr std::uint8_t kRealTimeContinue = 0xFBu;
constexpr std::uint8_t kRealTimeStop = 0xFCu;
constexpr std::uint8_t kSysExStart = 0xF0u;
constexpr std::uint8_t kSysExEnd = 0xF7u;

constexpr std::uint8_t kDataMax = 0x7Fu;

}  // namespace

void MidiParser::reset() noexcept {
    runningStatus_ = 0;
    data_[0] = 0;
    data_[1] = 0;
    dataCount_ = 0;
    inSysex_ = false;
}

std::uint8_t MidiParser::runningStatus() const noexcept {
    return runningStatus_;
}

bool MidiParser::inSysex() const noexcept {
    return inSysex_;
}

std::size_t MidiParser::dataBytesFor(std::uint8_t status) noexcept {
    const std::uint8_t kind = static_cast<std::uint8_t>(status & kStatusMask);
    if (kind == kStatusProgramChange || kind == kStatusChannelPressure) {
        return 1;
    }
    return 2;
}

MidiCcTarget MidiParser::ccTarget(std::uint8_t controller) noexcept {
    switch (controller) {
        case kCcCutoff:
            return MidiCcTarget::Cutoff;
        case kCcResonance:
            return MidiCcTarget::Resonance;
        case kCcEnvMod:
            return MidiCcTarget::EnvMod;
        case kCcDecay:
            return MidiCcTarget::Decay;
        case kCcAccent:
            return MidiCcTarget::Accent;
        case kCcDrive:
            return MidiCcTarget::Drive;
        default:
            return MidiCcTarget::None;
    }
}

float MidiParser::normalizeCc(std::uint8_t value) noexcept {
    const std::uint8_t clamped = std::min<std::uint8_t>(value, kDataMax);
    return static_cast<float>(clamped) / 127.0f;
}

float MidiParser::normalizePitchBend(int bend) noexcept {
    const int clamped = std::clamp(bend, kPitchBendMin, kPitchBendMax);
    return static_cast<float>(clamped) / static_cast<float>(kPitchBendCentre);
}

bool MidiParser::buildEvent(std::uint8_t status, const std::uint8_t* data,
                            MidiEvent& out) noexcept {
    out = MidiEvent{};
    if (data == nullptr) {
        return false;
    }
    const std::uint8_t kind = static_cast<std::uint8_t>(status & kStatusMask);
    const std::uint8_t channel = static_cast<std::uint8_t>(status & kChannelMask);
    out.channel = channel;

    switch (kind) {
        case kStatusNoteOff:
            out.type = MidiEventType::NoteOff;
            out.note = std::min<std::uint8_t>(data[0], kDataMax);
            out.velocity = std::min<std::uint8_t>(data[1], kDataMax);
            return true;

        case kStatusNoteOn:
            out.note = std::min<std::uint8_t>(data[0], kDataMax);
            out.velocity = std::min<std::uint8_t>(data[1], kDataMax);
            out.type = (out.velocity == 0) ? MidiEventType::NoteOff
                                           : MidiEventType::NoteOn;
            return true;

        case kStatusControlChange:
            out.type = MidiEventType::ControlChange;
            out.controller = std::min<std::uint8_t>(data[0], kDataMax);
            out.controllerValue = std::min<std::uint8_t>(data[1], kDataMax);
            out.target = ccTarget(out.controller);
            return true;

        case kStatusPitchBend: {
            const int lsb = static_cast<int>(std::min<std::uint8_t>(data[0], kDataMax));
            const int msb = static_cast<int>(std::min<std::uint8_t>(data[1], kDataMax));
            const int raw = lsb | (msb << 7);
            out.type = MidiEventType::PitchBend;
            out.bend = raw - kPitchBendCentre;
            return true;
        }

        default:
            // Polyphonic aftertouch, program change and channel pressure are
            // consumed by the parser but not exposed as events.
            out.type = MidiEventType::None;
            return false;
    }
}

bool MidiParser::feedByte(std::uint8_t byte, MidiEvent& out) noexcept {
    out = MidiEvent{};

    // System real-time messages: emitted immediately, state untouched.
    if (byte >= 0xF8u) {
        switch (byte) {
            case kRealTimeClock:
                out.type = MidiEventType::Clock;
                return true;
            case kRealTimeStart:
                out.type = MidiEventType::Start;
                return true;
            case kRealTimeContinue:
                out.type = MidiEventType::Continue;
                return true;
            case kRealTimeStop:
                out.type = MidiEventType::Stop;
                return true;
            default:
                // 0xF9, 0xFD, 0xFE are undefined real-time bytes: ignore.
                return false;
        }
    }

    // Status bytes.
    if (byte >= 0x80u) {
        if (byte == kSysExStart) {
            inSysex_ = true;
            runningStatus_ = 0;
            dataCount_ = 0;
            return false;
        }
        if (byte >= 0xF0u) {
            // SysEx end (0xF7) or other system common message: both cancel
            // running status and any partial channel message.
            inSysex_ = false;
            runningStatus_ = 0;
            dataCount_ = 0;
            return false;
        }
        // Channel voice status: any other status byte terminates SysEx.
        inSysex_ = false;
        runningStatus_ = byte;
        dataCount_ = 0;
        return false;
    }

    // Data bytes.
    if (inSysex_ || runningStatus_ == 0) {
        return false;
    }

    data_[dataCount_] = byte;
    ++dataCount_;
    const std::size_t need = dataBytesFor(runningStatus_);
    if (dataCount_ < need) {
        return false;
    }

    const std::uint8_t status = runningStatus_;
    dataCount_ = 0;
    return buildEvent(status, data_, out);
}

std::size_t MidiParser::parseBuffer(const std::uint8_t* data, std::size_t size,
                                    MidiEvent* out, std::size_t maxEvents) noexcept {
    if (data == nullptr || out == nullptr || size == 0 || maxEvents == 0) {
        return 0;
    }
    std::size_t count = 0;
    for (std::size_t i = 0; i < size; ++i) {
        MidiEvent event;
        if (feedByte(data[i], event)) {
            if (count < maxEvents) {
                out[count] = event;
                ++count;
            }
        }
    }
    return count;
}

bool MidiParser::decodeMessage(const std::uint8_t* data, std::size_t size,
                               MidiEvent& out) noexcept {
    out = MidiEvent{};
    if (data == nullptr || size == 0) {
        return false;
    }
    MidiParser parser;
    for (std::size_t i = 0; i < size; ++i) {
        MidiEvent event;
        if (parser.feedByte(data[i], event)) {
            out = event;
            return true;
        }
    }
    return false;
}

}  // namespace deep303
