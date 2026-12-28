// Headless verification suite for Deep 303 v1.0.
// Self-contained: uses its own check macros and returns non-zero on failure.
#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <type_traits>
#include <vector>

#include "../src/app/wav_export.h"
#include "../src/dsp/accent_circuit.h"
#include "../src/dsp/diode_ladder_filter.h"
#include "../src/dsp/slide_circuit.h"
#include "../src/dsp/vco.h"
#include "../src/midi/midi_device_manager.h"
#include "../src/midi/midi_parser.h"
#include "../src/seq/edit_history.h"
#include "../src/seq/pattern.h"
#include "../src/seq/presets.h"
#include "../src/seq/random_pattern.h"
#include "../src/seq/tap_tempo.h"

using namespace deep303;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kQuietNaN = std::numeric_limits<double>::quiet_NaN();

int g_checkCount = 0;
int g_failCount = 0;

void recordCheck(bool passed, const char* expression, const char* file, int line) {
    ++g_checkCount;
    if (!passed) {
        ++g_failCount;
        std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expression);
    }
}

}  // namespace

#define DEEP_CHECK(cond) recordCheck(static_cast<bool>(cond), #cond, __FILE__, __LINE__)

namespace {

struct BufferStats {
    bool finite = true;
    bool hasPositive = false;
    bool hasNegative = false;
    double peak = 0.0;
    double rms = 0.0;
};

BufferStats analyze(const std::vector<double>& buffer) {
    BufferStats stats;
    double sumSq = 0.0;
    for (const double v : buffer) {
        if (!std::isfinite(v)) {
            stats.finite = false;
            continue;
        }
        stats.peak = std::max(stats.peak, std::fabs(v));
        sumSq += v * v;
        stats.hasPositive = stats.hasPositive || (v > 0.0);
        stats.hasNegative = stats.hasNegative || (v < 0.0);
    }
    if (!buffer.empty()) {
        stats.rms = std::sqrt(sumSq / static_cast<double>(buffer.size()));
    }
    return stats;
}

MidiRawMessage makeMessage(std::uint8_t status, std::uint8_t data1, std::uint8_t data2, std::uint8_t length) {
    MidiRawMessage message;
    message.status = status;
    message.data1 = data1;
    message.data2 = data2;
    message.length = length;
    return message;
}

template <typename T>
concept NextSampleSource = requires(T& t) {
    { t.next() } -> std::convertible_to<double>;
};

template <typename T>
concept ProcessSampleSource = requires(T& t) {
    { t.process() } -> std::convertible_to<double>;
};

template <typename T>
concept TickSampleSource = requires(T& t) {
    { t.tick() } -> std::convertible_to<double>;
};

template <typename T>
double pullValue(T& source) {
    if constexpr (NextSampleSource<T>) {
        return static_cast<double>(source.next());
    } else if constexpr (ProcessSampleSource<T>) {
        return static_cast<double>(source.process());
    } else if constexpr (TickSampleSource<T>) {
        return static_cast<double>(source.tick());
    } else {
        (void)source;
        return kQuietNaN;
    }
}

template <typename F>
concept FilterProcess = requires(F& f, double x) {
    { f.process(x) } -> std::convertible_to<double>;
};

template <typename F>
concept FilterCutoffSetter = requires(F& f, double v) {
    f.setCutoffHz(v);
};

template <typename F>
concept FilterResonanceSetter = requires(F& f, double v) {
    f.setResonance(v);
};

template <typename F>
double runFilterSample(F& filter, double x) {
    if constexpr (FilterProcess<F>) {
        return static_cast<double>(filter.process(x));
    } else {
        (void)filter;
        (void)x;
        return kQuietNaN;
    }
}

template <typename F>
bool configureFilter(F& filter, double cutoffHz, double resonance) {
    if constexpr (FilterCutoffSetter<F> && FilterResonanceSetter<F>) {
        filter.setCutoffHz(cutoffHz);
        filter.setResonance(resonance);
        return true;
    } else {
        (void)filter;
        (void)cutoffHz;
        (void)resonance;
        return false;
    }
}

template <typename Osc>
concept WaveformSetter = requires(Osc& o, VcoWaveform w) {
    o.setWaveform(w);
};

template <typename Osc>
bool configureOscillator(Osc& osc, VcoWaveform waveform) {
    if constexpr (WaveformSetter<Osc>) {
        osc.setWaveform(waveform);
        return true;
    } else {
        (void)osc;
        (void)waveform;
        return false;
    }
}

template <typename A>
concept AccentApi = requires(A& a) {
    a.onStep(true);
    { a.outputs(1.0) } -> std::convertible_to<AccentOutputs>;
};

template <typename S>
concept SlideTargetSetter = requires(S& s) {
    s.glideTo(220.0);
};

template <typename S>
concept SlideTimeSetter = requires(S& s) {
    s.setTimeConstant(0.02);
};

template <typename H, typename P>
concept RedoApi = requires(H& h, P& p) {
    { h.redo(p) } -> std::convertible_to<bool>;
};

template <typename Parser>
concept MidiParseApi = requires(Parser& p, const MidiRawMessage& m) {
    Parser::decodeMessage(&m.status,1,std::declval<MidiEvent&>());

};

// ---------------------------------------------------------------------------
// Oscillator: saw and square must be finite and non-zero.
// ---------------------------------------------------------------------------
void testOscillatorWaveform(VcoWaveform waveform, const char* label) {
    Vco vco;
    vco.setSampleRate(44100.0);
    vco.setFrequency(110.0);
    DEEP_CHECK(configureOscillator(vco, waveform));

    std::vector<double> buffer;
    buffer.reserve(8192);
    for (int n = 0; n < 8192; ++n) {
        buffer.push_back(pullValue(vco));
    }
    const BufferStats stats = analyze(buffer);
    DEEP_CHECK(stats.finite);
    DEEP_CHECK(stats.peak > 0.05);
    DEEP_CHECK(stats.rms > 0.01);
    DEEP_CHECK(stats.hasPositive && stats.hasNegative);
    std::printf("%s: peak=%.4f rms=%.4f\n", label, stats.peak, stats.rms);
}

// ---------------------------------------------------------------------------
// Filter resonance sweep.
// ---------------------------------------------------------------------------
template <typename F>
double measureFilterRms(double resonance, bool& configured, bool& finite) {
    F filter(44100.0);
    configured = configureFilter(filter, 1200.0, resonance);
    constexpr double kSampleRate = 44100.0;
    constexpr std::size_t kFrames = 8192;
    constexpr std::size_t kSkip = kFrames / 4;
    double sumSq = 0.0;
    finite = true;
    for (std::size_t n = 0; n < kFrames; ++n) {
        const double phase = 2.0 * kPi * 1000.0 * static_cast<double>(n) / kSampleRate;
        const double y = runFilterSample(filter, 0.5 * std::sin(phase));
        if (!std::isfinite(y)) {
            finite = false;
            return 0.0;
        }
        if (n >= kSkip) {
            sumSq += y * y;
        }
    }
    return std::sqrt(sumSq / static_cast<double>(kFrames - kSkip));
}

template <typename F>
void testFilterResonanceSweep() {
    const std::array<double, 5> resonances = {0.0, 0.25, 0.5, 0.75, 0.95};
    std::array<double, 5> levels{};
    for (std::size_t i = 0; i < resonances.size(); ++i) {
        bool configured = false;
        bool finite = false;
        levels[i] = measureFilterRms<F>(resonances[i], configured, finite);
        DEEP_CHECK(configured);
        DEEP_CHECK(finite);
        DEEP_CHECK(levels[i] > 1.0e-4);
        DEEP_CHECK(levels[i] < 10.0);
    }
    DEEP_CHECK(levels[4] > levels[0]);
}

// ---------------------------------------------------------------------------
// Accent sweep: accented steps raise cutoff boost, env-mod, punch and shorten decay.
// ---------------------------------------------------------------------------
template <typename A>
void runAccentChecks(A& accent) {
    if constexpr (AccentApi<A>) {
        for (int i = 0; i < 8; ++i) {
            accent.onStep(false); accent.advance(4410);
        }
        const AccentOutputs quiet = accent.outputs(1.0);
        for (int i = 0; i < 4; ++i) {
            accent.onStep(true); accent.advance(4410);
        }
        const AccentOutputs loud = accent.outputs(1.0);
        DEEP_CHECK(std::isfinite(loud.cutoffBoostOctaves));
        DEEP_CHECK(loud.cutoffBoostOctaves > quiet.cutoffBoostOctaves);
        DEEP_CHECK(loud.envModScale > quiet.envModScale);
        DEEP_CHECK(loud.decayScale < quiet.decayScale);
        DEEP_CHECK(loud.vcaPunchGain > quiet.vcaPunchGain);
    } else {
        (void)accent;
        DEEP_CHECK(false);
    }
}

// ---------------------------------------------------------------------------
// Slide: exponential glide toward a new target, monotonic and settling.
// ---------------------------------------------------------------------------
template <typename S>
void runSlideChecks(S& slide) {
    if constexpr (SlideTargetSetter<S>) {
        if constexpr (SlideTimeSetter<S>) {
            slide.setTimeConstant(0.02);
        }
        slide.glideTo(110.0);
        for (int i = 0; i < 4410; ++i) {
            (void)pullValue(slide);
        }
        slide.glideTo(220.0);
        std::vector<double> trace;
        trace.reserve(8820);
        for (int i = 0; i < 8820; ++i) {
            trace.push_back(pullValue(slide));
        }
        const BufferStats stats = analyze(trace);
        DEEP_CHECK(stats.finite);
        bool monotone = true;
        for (std::size_t i = 1; i < trace.size(); ++i) {
            if (trace[i] + 1.0e-9 < trace[i - 1]) {
                monotone = false;
            }
        }
        DEEP_CHECK(monotone);
        DEEP_CHECK(trace.front() > 110.0 && trace.front() < 220.0);
        DEEP_CHECK(std::fabs(trace.back() - 220.0) < 2.2);
    } else {
        (void)slide;
        DEEP_CHECK(false);
    }
}

// ---------------------------------------------------------------------------
// Presets: names, validity, and rendering through the oscillator.
// ---------------------------------------------------------------------------
template <typename P>
bool allStepsValid(const P& pattern) {
    if constexpr (requires(const P& p) { p.steps()[0].isValid(); }) {
        bool ok = true;
        for (const auto& step : pattern.steps()) {
            ok = ok && step.isValid();
        }
        return ok;
    } else {
        (void)pattern;
        return false;
    }
}

template <typename P>
void renderPatternThroughVco(const P& pattern, const char* label) {
    if constexpr (requires(const P& p) { p.steps()[0].midiNote(); }) {
        Vco vco;
        vco.setSampleRate(44100.0);
        DEEP_CHECK(configureOscillator(vco, VcoWaveform::Saw));
        std::vector<double> buffer;
        for (const auto& step : pattern.steps()) {
            const double hz = 440.0 * std::pow(2.0, (static_cast<double>(step.midiNote()) - 69.0) / 12.0);
            vco.setFrequency(hz);
            for (int n = 0; n < 128; ++n) {
                buffer.push_back(pullValue(vco));
            }
        }
        const BufferStats stats = analyze(buffer);
        DEEP_CHECK(stats.finite);
        DEEP_CHECK(stats.peak > 0.01);
        std::printf("%s rendered %zu samples peak=%.4f rms=%.4f\n", label, buffer.size(), stats.peak, stats.rms);
    } else {
        (void)pattern;
        (void)label;
        DEEP_CHECK(false);
    }
}

void testPresets() {
    for (std::size_t i = 0; i < kBuiltInPresetCount; ++i) {
        DEEP_CHECK(builtInPresetName(i) != nullptr);
        const std::optional<Pattern> preset = builtInPreset(i);
        DEEP_CHECK(preset.has_value());
        if (preset.has_value()) {
            DEEP_CHECK(allStepsValid(*preset));
            renderPatternThroughVco(*preset, builtInPresetName(i));
        }
    }
    DEEP_CHECK(builtInPresetName(kBuiltInPresetCount) == nullptr);
    DEEP_CHECK(!builtInPreset(kBuiltInPresetCount).has_value());
    DEEP_CHECK(std::strcmp(builtInPresetName(0), builtInPresetName(1)) != 0);
}

// ---------------------------------------------------------------------------
// Undo / redo through EditHistory.
// ---------------------------------------------------------------------------
template <typename P>
void testUndoRedo(const P& base) {
    if constexpr (requires(P& p) { p.steps()[0].accent; }) {
        EditHistory history(8);
        P scratch = base;
        DEEP_CHECK(!history.undo(scratch));

        P before = base;
        P after = base;
        after.steps()[0].accent = !after.steps()[0].accent;
        after.steps()[3].accent = !after.steps()[3].accent;
        DEEP_CHECK(before.steps()[0].accent != after.steps()[0].accent);

        history.recordEdit(before);
        P current = after;
        DEEP_CHECK(history.undo(current));
        DEEP_CHECK(current.steps()[0].accent == before.steps()[0].accent);
        DEEP_CHECK(current.steps()[3].accent == before.steps()[3].accent);

        if constexpr (RedoApi<EditHistory, P>) {
            DEEP_CHECK(history.redo(current));
            DEEP_CHECK(current.steps()[0].accent == after.steps()[0].accent);
            DEEP_CHECK(current.steps()[3].accent == after.steps()[3].accent);
        } else {
            DEEP_CHECK(false);
        }
    } else {
        DEEP_CHECK(false);
    }
}

// ---------------------------------------------------------------------------
// MIDI decode and raw queue.
// ---------------------------------------------------------------------------
template <typename Parser>
void testMidiDecodeWith() {
    if constexpr (MidiParseApi<Parser>) {
        auto decode = [](MidiRawMessage m) {
            const uint8_t bytes[]={m.status,m.data1,m.data2};
            MidiEvent e{};
            DEEP_CHECK(Parser::decodeMessage(bytes,m.length,e));
            return e;
        };
        const auto noteOn = decode(makeMessage(0x90u, 60u, 100u, 3u));
        DEEP_CHECK(noteOn.type == MidiEventType::NoteOn);
        DEEP_CHECK(noteOn.note == 60);
        DEEP_CHECK(noteOn.velocity == 100);

        const auto noteOffViaZero = decode(makeMessage(0x90u, 60u, 0u, 3u));
        DEEP_CHECK(noteOffViaZero.type == MidiEventType::NoteOff);

        const auto noteOff = decode(makeMessage(0x80u, 60u, 64u, 3u));
        DEEP_CHECK(noteOff.type == MidiEventType::NoteOff);

        const auto cc = decode(makeMessage(0xB0u, 74u, 127u, 3u));
        DEEP_CHECK(cc.type == MidiEventType::ControlChange);

        const auto bend = decode(makeMessage(0xE0u, 0u, 64u, 3u));
        DEEP_CHECK(bend.type == MidiEventType::PitchBend);

        const auto clock = decode(makeMessage(0xF8u, 0u, 0u, 1u));
        DEEP_CHECK(clock.type == MidiEventType::Clock);
    } else {
        DEEP_CHECK(false);
    }
}

void testMidiQueue() {
    auto queue = std::make_unique<MidiRawQueue>();
    DEEP_CHECK(queue->tryPush(makeMessage(0x90u, 60u, 100u, 3u)));
}

// ---------------------------------------------------------------------------
// Deterministic generator and tap tempo.
// ---------------------------------------------------------------------------
void testSplitMix64() {
    SplitMix64 a(1234u);
    SplitMix64 b(1234u);
    bool same = true;
    bool inRange = true;
    for (int i = 0; i < 256; ++i) {
        const std::uint64_t x = a.next();
        same = same && (x == b.next());
        const double u = a.nextUnit();
        same = same && u == b.nextUnit();
        inRange = inRange && (u >= 0.0) && (u < 1.0);
        auto v=a.nextBelow(16u);
        same = same && v == b.nextBelow(16u);
        inRange = inRange && v < 16u;
    }
    DEEP_CHECK(same);
    DEEP_CHECK(inRange);
    DEEP_CHECK(a.nextBelow(0u) == 0u);
}

void testTapTempo() {
    TapTempo tempo(2.0);
    (void)tempo.tap(0.0);
    (void)tempo.tap(0.5);
    (void)tempo.tap(1.0);
    const double bpm = tempo.tap(1.5);
    DEEP_CHECK(std::isfinite(bpm));
    DEEP_CHECK(std::fabs(bpm - 120.0) < 0.5);
}

// ---------------------------------------------------------------------------
// WAV export format contract.
// ---------------------------------------------------------------------------
void testWavContract() {
    DEEP_CHECK(kWavSampleRate == 44100u);
    DEEP_CHECK(kWavChannels == 2u);
    DEEP_CHECK(kWavBitsPerSample == 16u);
    const WavFormat format{};
    DEEP_CHECK(format.sampleRate == kWavSampleRate);
    DEEP_CHECK(format.channels == kWavChannels);
    DEEP_CHECK(format.bitsPerSample == kWavBitsPerSample);
}

}  // namespace

int main() {
    testSplitMix64();
    testTapTempo();
    testPresets();
    testOscillatorWaveform(VcoWaveform::Saw, "saw");
    testOscillatorWaveform(VcoWaveform::Square, "square");
    testFilterResonanceSweep<DiodeLadderFilter>();

    AccentCircuit accent(44100.0);
    runAccentChecks(accent);

    SlideCircuit slide(44100.0);
    runSlideChecks(slide);

    if (auto preset = builtInPreset(0)) {
        testUndoRedo(*preset);
    } else {
        DEEP_CHECK(false);
    }

    testMidiDecodeWith<MidiParser>();
    testMidiQueue();
    testWavContract();

    std::printf("%d checks, %d failures\n", g_checkCount, g_failCount);
    return g_failCount == 0 ? 0 : 1;
}
