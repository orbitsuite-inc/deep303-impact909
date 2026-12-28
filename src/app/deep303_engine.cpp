#include "deep303_engine.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <memory>
#include <string>
#include <vector>

namespace deep303 {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDefaultRate = 44100.0;
constexpr double kMinRate = 8000.0;
constexpr double kMaxRate = 192000.0;
constexpr double kDenormalFloor = 1.0e-30;
constexpr double kBaseCutoffHz = 80.0;
constexpr double kMinCutoffHz = 30.0;
constexpr double kCutoffOctaves = 6.0;
constexpr double kEnvModOctaves = 4.5;
constexpr double kAccentCutoffOctaves = 1.2;
constexpr double kAccentEnvBoost = 0.8;
constexpr double kAccentDecayShorten = 0.55;
constexpr double kAccentPunch = 0.35;
constexpr double kMaxResonanceK = 3.9;
constexpr double kDecayMinSec = 0.04;
constexpr double kDecaySpanSec = 1.1;
constexpr double kAttackSec = 0.002;
constexpr double kReleaseSec = 0.03;
constexpr double kGlideSec = 0.06;
constexpr double kGateFraction = 0.6;
constexpr double kSwingMaxFraction = 1.0 / 3.0;
constexpr double kMaxDelaySec = 2.0;
constexpr double kDelayFeedbackMax = 0.9;
constexpr double kDelayBeats = 0.75;
constexpr double kDcCutoffHz = 20.0;
constexpr double kMinBpm = 20.0;
constexpr double kMaxBpm = 300.0;
constexpr double kVoiceGain = 0.6;
constexpr double kOutputGain = 0.9;
constexpr double kMaxDriveGain = 8.0;
constexpr double kTapTimeoutSec = 2.0;
constexpr std::size_t kTapCapacity = 8;
constexpr std::size_t kExportLoops = 4;
constexpr double kExportTailSec = 1.0;
constexpr std::uint64_t kGoldenGamma = 0x9E3779B97F4A7C15ULL;
constexpr std::uint64_t kMixMul1 = 0xBF58476D1CE4E5B9ULL;
constexpr std::uint64_t kMixMul2 = 0x94D049BB133111EBULL;
constexpr std::uint8_t kAcidScale[6] = {0, 3, 5, 6, 7, 10};

double finiteOr(double v, double fallback) noexcept {
    return std::isfinite(v) ? v : fallback;
}

double clampRange(double v, double lo, double hi) noexcept {
    return std::clamp(finiteOr(v, lo), lo, hi);
}

double clamp01(double v) noexcept {
    return clampRange(v, 0.0, 1.0);
}

double flushTiny(double v) noexcept {
    return (std::fabs(v) < kDenormalFloor) ? 0.0 : v;
}

double midiToHzImpl(double midi) noexcept {
    return 440.0 * std::exp2((midi - 69.0) / 12.0);
}

// Polynomial band-limited step residual (polyBLEP), t in [0, 1), dt = phase increment.
double polyBlep(double t, double dt) noexcept {
    if (t < dt) {
        const double x = t / dt;
        return x + x - x * x - 1.0;
    }
    if (t > 1.0 - dt) {
        const double x = (t - 1.0) / dt;
        return x * x + x + x + 1.0;
    }
    return 0.0;
}

EngineStep sanitizeStep(EngineStep s) noexcept {
    s.note = static_cast<std::uint8_t>(std::clamp(static_cast<int>(s.note), 0, 11));
    s.octave = static_cast<std::uint8_t>(std::clamp(static_cast<int>(s.octave), 1, 5));
    s.octaveOffset = static_cast<std::int8_t>(std::clamp(static_cast<int>(s.octaveOffset), -1, 1));
    if (static_cast<std::uint8_t>(s.gate) > 2u) {
        s.gate = EngineGate::Gate;
    }
    s.microtiming = clampRange(s.microtiming, -0.5, 0.5);
    return s;
}

int midiNoteOf(const EngineStep& s) noexcept {
    const int m = 12 * (static_cast<int>(s.octave) + 1) + static_cast<int>(s.note) +
                  12 * static_cast<int>(s.octaveOffset);
    return std::clamp(m, 0, 127);
}

double tuningSemis(const EngineParams& p) noexcept {
    return (clamp01(p.tuning) - 0.5) * 2.0;
}

double decaySeconds(double decayParam, double accent) noexcept {
    return (kDecayMinSec + clamp01(decayParam) * kDecaySpanSec) *
           (1.0 - kAccentDecayShorten * clamp01(accent));
}

void setParamValue(EngineParams& p, EngineParam id, double value) noexcept {
    if (!std::isfinite(value)) {
        return;
    }
    switch (id) {
    case EngineParam::Tuning: p.tuning = clamp01(value); break;
    case EngineParam::Cutoff: p.cutoff = clamp01(value); break;
    case EngineParam::Resonance: p.resonance = clamp01(value); break;
    case EngineParam::EnvMod: p.envMod = clamp01(value); break;
    case EngineParam::Decay: p.decay = clamp01(value); break;
    case EngineParam::Accent: p.accent = clamp01(value); break;
    case EngineParam::Overdrive: p.overdrive = clamp01(value); break;
    case EngineParam::DelayMix: p.delayMix = clamp01(value); break;
    case EngineParam::DelayFeedback: p.delayFeedback = clampRange(value, 0.0, kDelayFeedbackMax); break;
    case EngineParam::Waveform: p.square = (value >= 0.5); break;
    case EngineParam::Swing: p.swing = clamp01(value); break;
    case EngineParam::Bpm: p.bpm = clampRange(value, kMinBpm, kMaxBpm); break;
    case EngineParam::Volume: p.volume = clamp01(value); break;
    case EngineParam::PitchBend: p.pitchBend = clampRange(value, -2.0, 2.0); break;
    case EngineParam::None: break;
    }
}

template <std::size_t D>
void pushBounded(std::array<EnginePattern, D>& stack, std::size_t& count, const EnginePattern& p) noexcept {
    if (count == D) {
        for (std::size_t i = 1; i < D; ++i) {
            stack[i - 1] = stack[i];
        }
        count = D - 1;
    }
    stack[count] = p;
    ++count;
}

// Deterministic SplitMix64 generator (Steele, Lea, Flood).
struct SplitMixState {
    std::uint64_t state = 0;
    std::uint64_t next() noexcept {
        state += kGoldenGamma;
        std::uint64_t z = state;
        z = (z ^ (z >> 30u)) * kMixMul1;
        z = (z ^ (z >> 27u)) * kMixMul2;
        return z ^ (z >> 31u);
    }
};

// Mutable pattern/parameter/history state. The audio thread owns one copy and
// the GUI owns a mirror that receives the same commands in the same order.
struct State {
    EnginePattern pattern;
    EngineParams params;
    bool playing = false;
    std::array<EnginePattern, kEngineHistoryDepth> undo{};
    std::size_t undoCount = 0;
    std::array<EnginePattern, kEngineHistoryDepth> redo{};
    std::size_t redoCount = 0;
};

void pushUndo(State& s) noexcept {
    pushBounded(s.undo, s.undoCount, s.pattern);
    s.redoCount = 0;
}

void undoPattern(State& s) noexcept {
    if (s.undoCount == 0) {
        return;
    }
    pushBounded(s.redo, s.redoCount, s.pattern);
    --s.undoCount;
    s.pattern = s.undo[s.undoCount];
}

void redoPattern(State& s) noexcept {
    if (s.redoCount == 0) {
        return;
    }
    pushBounded(s.undo, s.undoCount, s.pattern);
    --s.redoCount;
    s.pattern = s.redo[s.redoCount];
}

void applyStateCommand(State& s, const EngineCommand& c) noexcept {
    switch (c.type) {
    case EngineCommandType::Play:
        s.playing = true;
        break;
    case EngineCommandType::Stop:
        s.playing = false;
        break;
    case EngineCommandType::SetParam:
        setParamValue(s.params, c.param, c.value);
        break;
    case EngineCommandType::SetStep:
        if (static_cast<std::size_t>(c.index) < s.pattern.length) {
            pushUndo(s);
            s.pattern.steps[c.index] = sanitizeStep(c.step);
        }
        break;
    case EngineCommandType::SetLength: {
        const std::size_t newLen = static_cast<std::size_t>(
            std::clamp(static_cast<std::uint32_t>(c.count), static_cast<std::uint32_t>(kEngineMinSteps),
                       static_cast<std::uint32_t>(kEngineMaxSteps)));
        if (newLen != s.pattern.length) {
            pushUndo(s);
            s.pattern.length = newLen;
        }
        break;
    }
    case EngineCommandType::LoadPreset:
        if (static_cast<std::size_t>(c.index) < kEnginePresetCount) {
            pushUndo(s);
            s.pattern = Deep303Engine::presetPattern(static_cast<std::size_t>(c.index));
        }
        break;
    case EngineCommandType::Randomize:
        pushUndo(s);
        s.pattern = Deep303Engine::randomPattern(c.seed, s.pattern.length);
        break;
    case EngineCommandType::ClearPattern: {
        pushUndo(s);
        EngineStep blank;
        blank.gate = EngineGate::Rest;
        for (auto& st : s.pattern.steps) {
            st = blank;
        }
        break;
    }
    case EngineCommandType::Undo:
        undoPattern(s);
        break;
    case EngineCommandType::Redo:
        redoPattern(s);
        break;
    case EngineCommandType::None:
    case EngineCommandType::NoteOn:
    case EngineCommandType::NoteOff:
    default:
        break;
    }
}

// Bounded single-producer / single-consumer ring buffer with embedded storage.
template <typename T, std::size_t N>
class SpscRing {
public:
    bool push(const T& value) noexcept {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        if (head - tail >= N) {
            return false;
        }
        slots_[head % N] = value;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    bool pop(T& value) noexcept {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        const std::size_t head = head_.load(std::memory_order_acquire);
        if (head == tail) {
            return false;
        }
        value = slots_[tail % N];
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

private:
    std::array<T, N> slots_{};
    alignas(64) std::atomic<std::size_t> head_{0};
    alignas(64) std::atomic<std::size_t> tail_{0};
};

// Trapezoidal (TPT) four-pole ladder with global resonance feedback. The
// feedback uses the previous output sample and each stage saturates through tanh.
class Ladder {
public:
    double process(double x, double g, double k) noexcept {
        const double gg = g / (1.0 + g);
        double in = std::tanh(finiteOr(x, 0.0) - k * last_);
        double y = 0.0;
        for (std::size_t i = 0; i < kStages; ++i) {
            const double v = (in - state_[i]) * gg;
            y = v + state_[i];
            state_[i] = flushTiny(clampRange(y + v, -8.0, 8.0));
            in = std::tanh(y);
        }
        last_ = flushTiny(clampRange(y, -8.0, 8.0));
        return y;
    }

private:
    static constexpr std::size_t kStages = 4;
    std::array<double, kStages> state_{};
    double last_ = 0.0;
};

// Polyblep saw / square oscillator.
class Oscillator {
public:
    double render(double dt, bool square) noexcept {
        double y = 0.0;
        if (!square) {
            y = 2.0 * phase_ - 1.0 - polyBlep(phase_, dt);
        } else {
            double p2 = phase_ + 0.5;
            if (p2 >= 1.0) {
                p2 -= 1.0;
            }
            y = (phase_ < 0.5 ? 1.0 : -1.0) + polyBlep(phase_, dt) - polyBlep(p2, dt);
        }
        phase_ += dt;
        if (phase_ >= 1.0) {
            phase_ -= 1.0;
        }
        return y;
    }

private:
    double phase_ = 0.0;
};

struct VoiceSettings {
    double cutoff = 0.5;
    double resonance = 0.5;
    double envMod = 0.5;
    double drive = 0.0;
    bool square = false;
    double bendSemis = 0.0;
};

class Voice {
public:
    void setSampleRate(double sampleRate) noexcept {
        sr_ = sampleRate;
        glideCoef_ = 1.0 - std::exp(-1.0 / (kGlideSec * sr_));
        attackCoef_ = 1.0 - std::exp(-1.0 / (kAttackSec * sr_));
        releaseCoef_ = 1.0 - std::exp(-1.0 / (kReleaseSec * sr_));
        dcCoef_ = std::exp(-2.0 * kPi * kDcCutoffHz / sr_);
        fenvDecay_ = std::exp(-1.0 / (kDecayMinSec * sr_));
    }

    void noteOn(double hz, bool retrigger, bool glide, double accentAmount, double decaySec) noexcept {
        pitchTarget_ = hz;
        if (!glide) {
            pitchCur_ = hz;
        }
        if (retrigger) {
            fenv_ = 1.0;
        }
        gateOn_ = true;
        accent_ = clamp01(accentAmount);
        fenvDecay_ = std::exp(-1.0 / (clampRange(decaySec, 0.001, 10.0) * sr_));
    }

    void noteOff() noexcept {
        gateOn_ = false;
    }

    double render(const VoiceSettings& s) noexcept {
        const double ampTarget = gateOn_ ? 1.0 : 0.0;
        const double ampCoef = gateOn_ ? attackCoef_ : releaseCoef_;
        ampLevel_ = flushTiny(ampLevel_ + (ampTarget - ampLevel_) * ampCoef);
        fenv_ = flushTiny(fenv_ * fenvDecay_);

        const double diff = pitchTarget_ - pitchCur_;
        if (std::fabs(diff) < 0.01) {
            pitchCur_ = pitchTarget_;
        } else {
            pitchCur_ += diff * glideCoef_;
        }

        const double hz = pitchCur_ * std::exp2(s.bendSemis / 12.0);
        const double dt = clampRange(hz / sr_, 0.0, 0.45);
        const double raw = osc_.render(dt, s.square);

        const double boost = 1.0 + kAccentEnvBoost * accent_;
        const double envOct = s.envMod * kEnvModOctaves * boost * fenv_;
        const double cutOct = s.cutoff * kCutoffOctaves + kAccentCutoffOctaves * accent_;
        const double fc = clampRange(kBaseCutoffHz * std::exp2(cutOct + envOct), kMinCutoffHz, 0.45 * sr_);
        const double g = std::tan(kPi * fc / sr_);
        const double k = clampRange(s.resonance * kMaxResonanceK, 0.0, kMaxResonanceK);

        const double filt = ladder_.process(raw, g, k);
        const double vca = ampLevel_ * (1.0 + kAccentPunch * accent_);
        const double x = filt * vca * kVoiceGain;

        const double gain = 1.0 + kMaxDriveGain * clamp01(s.drive);
        const double od = std::tanh(gain * x) / std::tanh(gain);

        const double y = od - dcX_ + dcCoef_ * dcY_;
        dcX_ = flushTiny(od);
        dcY_ = flushTiny(y);
        return clampRange(y, -1.5, 1.5);
    }

private:
    Oscillator osc_;
    Ladder ladder_;
    double sr_ = kDefaultRate;
    double pitchCur_ = 110.0;
    double pitchTarget_ = 110.0;
    double glideCoef_ = 0.0;
    double ampLevel_ = 0.0;
    double attackCoef_ = 0.0;
    double releaseCoef_ = 0.0;
    double fenv_ = 0.0;
    double fenvDecay_ = 0.0;
    double accent_ = 0.0;
    bool gateOn_ = false;
    double dcX_ = 0.0;
    double dcY_ = 0.0;
    double dcCoef_ = 0.0;
};

// Tempo-synced stereo ping-pong delay with preallocated circular buffers.
class DelayLine {
public:
    void prepare(double sampleRate) {
        size_ = static_cast<std::size_t>(kMaxDelaySec * sampleRate) + 4u;
        left_.assign(size_, 0.0f);
        right_.assign(size_, 0.0f);
        write_ = 0;
    }

    void process(double dry, double feedback, double mix, double delaySamples,
                 double& outL, double& outR) noexcept {
        if (size_ < 4u) {
            outL = dry;
            outR = dry;
            return;
        }
        const double d = clampRange(delaySamples, 1.0, static_cast<double>(size_ - 2u));
        const double dl = readAt(left_, d);
        const double dr = readAt(right_, d);
        left_[write_] = static_cast<float>(clampRange(dry + feedback * dr, -4.0, 4.0));
        right_[write_] = static_cast<float>(clampRange(dl, -4.0, 4.0));
        write_ = (write_ + 1u) % size_;
        outL = dry + mix * dl;
        outR = dry + mix * dr;
    }

private:
    double readAt(const std::vector<float>& buf, double d) const noexcept {
        const double sz = static_cast<double>(size_);
        double pos = static_cast<double>(write_) + sz - d;
        while (pos >= sz) {
            pos -= sz;
        }
        std::size_t i0 = static_cast<std::size_t>(pos);
        if (i0 >= size_) {
            i0 = size_ - 1u;
        }
        const std::size_t i1 = (i0 + 1u < size_) ? i0 + 1u : 0u;
        const double f = pos - static_cast<double>(i0);
        return static_cast<double>(buf[i0]) * (1.0 - f) + static_cast<double>(buf[i1]) * f;
    }

    std::vector<float> left_;
    std::vector<float> right_;
    std::size_t size_ = 0;
    std::size_t write_ = 0;
};

double noteDecayFromParams(const EngineParams& p, double acc) noexcept {
    return decaySeconds(p.decay, acc);
}

// Sequencer plus voice plus delay renderer. Owns the audio-thread state.
class Renderer {
public:
    explicit Renderer(double sampleRate) {
        setSampleRate(sampleRate);
    }

    void setSampleRate(double sampleRate) {
        sr_ = clampRange(sampleRate, kMinRate, kMaxRate);
        voice_.setSampleRate(sr_);
        delay_.prepare(sr_);
    }

    bool synced=false;
    uint64_t generation=0;
    void align(bool enabled,uint64_t run,double phase,double bpm,double swing){
        if(!enabled){
            if(synced){stopTransport();synced=false;generation=0;}
            return;
        }
        bool join=!synced||generation!=run;
        synced=true;generation=run;
        double old=stepLengthSamples();
        state.params.bpm=bpm;state.params.swing=swing;
        pos_*=stepLengthSamples()/old;gateOffPos_*=stepLengthSamples()/old;
        if(!run){if(state.playing)stopTransport();return;}
        double len=stepLengthSamples();
        double error=phase-pos_/len;
        if(join||!state.playing||std::abs(error)>.55){
            startTransport();voice_.noteOff();
            pos_=phase*len;
            counter_=static_cast<uint64_t>(std::max(0.,std::floor(phase)));
            if(counter_ && trigTime(counter_,len)>pos_)--counter_;
        }else{
            pos_+=std::clamp(error*.18,-.015,.015)*len;
        }
        nextTrigger_=trigTime(counter_,len);
    }
    void startTransport() noexcept {
        state.playing = true;
        pos_ = 0.0;
        counter_ = 0;
        gateOffArmed_ = false;
        nextTrigger_ = trigTime(0, stepLengthSamples());
        playhead_.store(0u, std::memory_order_relaxed);
        pushEvent(EngineEventType::Transport, 0u, true);
    }

    void stopTransport() noexcept {
        state.playing = false;
        gateOffArmed_ = false;
        voice_.noteOff();
        pushEvent(EngineEventType::Transport, 0u, false);
    }

    void applyCommand(const EngineCommand& cmd) noexcept {
        switch (cmd.type) {
        case EngineCommandType::SetParam:{
            if(synced&&(cmd.param==EngineParam::Bpm||cmd.param==EngineParam::Swing))break;
            double old=stepLengthSamples();
            applyStateCommand(state,cmd);
            if(cmd.param==EngineParam::Bpm||cmd.param==EngineParam::Swing){
                double len=stepLengthSamples();
                pos_*=len/old;gateOffPos_*=len/old;nextTrigger_=trigTime(counter_,len);
            }
            break;
        }
        case EngineCommandType::Play:
            if(synced)break;
            applyStateCommand(state, cmd);
            startTransport();
            break;
        case EngineCommandType::Stop:
            if(synced)break;
            applyStateCommand(state, cmd);
            stopTransport();
            break;
        case EngineCommandType::NoteOn: {
            auditioning_ = true;
            auditionNote_ = cmd.note;
            const double hz = midiToHzImpl(static_cast<double>(cmd.note) + tuningSemis(state.params));
            gateOffArmed_ = false;
            voice_.noteOn(hz, true, false, 0.0, noteDecayFromParams(state.params, 0.0));
            break;
        }
        case EngineCommandType::NoteOff:
            if (auditioning_ && cmd.note == auditionNote_) {
                auditioning_ = false;
                voice_.noteOff();
            }
            break;
        case EngineCommandType::None:
            break;
        default:
            applyStateCommand(state, cmd);
            break;
        }
    }

    void render(float* left, float* right, std::size_t frames) noexcept {
        const EngineParams p = state.params;
        const double stepLen = stepLengthSamples();
        const VoiceSettings vs{clamp01(p.cutoff), clamp01(p.resonance), clamp01(p.envMod),
                               clamp01(p.overdrive), p.square, clampRange(p.pitchBend, -2.0, 2.0)};
        const double bpm = clampRange(p.bpm, kMinBpm, kMaxBpm);
        const double delaySamples = kDelayBeats * 60.0 / bpm * sr_;
        const double fb = clampRange(p.delayFeedback, 0.0, kDelayFeedbackMax);
        const double mix = clamp01(p.delayMix);
        const double vol = clamp01(p.volume) * kOutputGain;

        double peakL = 0.0;
        double peakR = 0.0;
        double sumL = 0.0;
        double sumR = 0.0;

        for (std::size_t f = 0; f < frames; ++f) {
            if (state.playing) {
                int guard = 0;
                while (pos_ >= nextTrigger_ && guard < 4) {
                    fireStep(stepLen);
                    ++guard;
                }
                if (gateOffArmed_ && pos_ >= gateOffPos_) {
                    gateOffArmed_ = false;
                    voice_.noteOff();
                }
            }

            const double dry = voice_.render(vs);
            double wl = 0.0;
            double wr = 0.0;
            delay_.process(dry, fb, mix, delaySamples, wl, wr);
            const double ol = clampRange(wl * vol, -1.0, 1.0);
            const double orr = clampRange(wr * vol, -1.0, 1.0);
            left[f] = static_cast<float>(ol);
            right[f] = static_cast<float>(orr);

            peakL = std::max(peakL, std::fabs(ol));
            peakR = std::max(peakR, std::fabs(orr));
            sumL += ol * ol;
            sumR += orr * orr;
            pos_ += 1.0;
        }

        if (frames > 0u) {
            const double n = static_cast<double>(frames);
            const float pl = static_cast<float>(peakL);
            const float pr = static_cast<float>(peakR);
            if (pl > peakL_.load(std::memory_order_relaxed)) {
                peakL_.store(pl, std::memory_order_relaxed);
            }
            if (pr > peakR_.load(std::memory_order_relaxed)) {
                peakR_.store(pr, std::memory_order_relaxed);
            }
            rmsL_.store(static_cast<float>(std::sqrt(sumL / n)), std::memory_order_relaxed);
            rmsR_.store(static_cast<float>(std::sqrt(sumR / n)), std::memory_order_relaxed);
        }
    }

    EngineMeters takeMeters() noexcept {
        EngineMeters m;
        m.peakLeft = peakL_.exchange(0.0f, std::memory_order_relaxed);
        m.peakRight = peakR_.exchange(0.0f, std::memory_order_relaxed);
        m.rmsLeft = rmsL_.load(std::memory_order_relaxed);
        m.rmsRight = rmsR_.load(std::memory_order_relaxed);
        return m;
    }

    std::size_t currentStep() const noexcept {
        return static_cast<std::size_t>(playhead_.load(std::memory_order_relaxed));
    }

    State state;
    SpscRing<EngineEvent, kEngineEventCapacity> events;

private:
    double stepLengthSamples() const noexcept {
        const double bpm = clampRange(state.params.bpm, kMinBpm, kMaxBpm);
        return sr_ * 60.0 / (bpm * 4.0);
    }

    double trigTime(std::uint64_t n, double stepLen) const noexcept {
        const std::size_t len = state.pattern.length;
        const std::size_t idx = static_cast<std::size_t>(n % static_cast<std::uint64_t>(len));
        double t = static_cast<double>(n) * stepLen;
        if ((n & 1u) != 0u) {
            t += clamp01(state.params.swing) * kSwingMaxFraction * stepLen;
        }
        t += state.pattern.steps[idx].microtiming * stepLen;
        return t;
    }

    void pushEvent(EngineEventType type, std::uint32_t index, bool flag) noexcept {
        EngineEvent e;
        e.type = type;
        e.index = index;
        e.flag = flag;
        events.push(e);
    }

    void fireStep(double stepLen) noexcept {
        const EngineParams& p = state.params;
        const std::size_t len = state.pattern.length;
        const std::size_t idx = static_cast<std::size_t>(counter_ % static_cast<std::uint64_t>(len));
        const EngineStep& s = state.pattern.steps[idx];
        const EngineStep& prev = state.pattern.steps[(idx + len - 1u) % len];
        const EngineStep& next = state.pattern.steps[(idx + 1u) % len];
        const double acc = s.accent ? clamp01(p.accent) : 0.0;
        const double tau = noteDecayFromParams(p, acc);

        switch (s.gate) {
        case EngineGate::Rest:
            gateOffArmed_ = false;
            voice_.noteOff();
            break;
        case EngineGate::Tie:
            break;
        case EngineGate::Gate: {
            const bool glide = prev.slide && prev.gate != EngineGate::Rest;
            const double hz = midiToHzImpl(static_cast<double>(midiNoteOf(s)) + tuningSemis(p));
            voice_.noteOn(hz, !glide, glide, acc, tau);
            if (!s.slide && next.gate != EngineGate::Tie) {
                gateOffArmed_ = true;
                gateOffPos_ = pos_ + stepLen * kGateFraction;
            } else {
                gateOffArmed_ = false;
            }
            break;
        }
        }

        playhead_.store(static_cast<std::uint32_t>(idx), std::memory_order_relaxed);
        pushEvent(EngineEventType::StepFired, static_cast<std::uint32_t>(idx), s.accent);
        ++counter_;
        nextTrigger_ = trigTime(counter_, stepLen);
    }

    double sr_ = kDefaultRate;
    Voice voice_;
    DelayLine delay_;
    double pos_ = 0.0;
    double nextTrigger_ = 0.0;
    double gateOffPos_ = 0.0;
    std::uint64_t counter_ = 0;
    bool gateOffArmed_ = false;
    bool auditioning_ = false;
    std::uint8_t auditionNote_ = 0;
    std::atomic<std::uint32_t> playhead_{0};
    std::atomic<float> peakL_{0.0f};
    std::atomic<float> peakR_{0.0f};
    std::atomic<float> rmsL_{0.0f};
    std::atomic<float> rmsR_{0.0f};
};

constexpr EngineGate kGateStep = EngineGate::Gate;
constexpr EngineGate kTieStep = EngineGate::Tie;
constexpr EngineGate kRestStep = EngineGate::Rest;

constexpr EngineStep st(std::uint8_t note, std::uint8_t octave, EngineGate gate, bool accent,
                        bool slide, std::int8_t offset) noexcept {
    EngineStep s;
    s.note = note;
    s.octave = octave;
    s.octaveOffset = offset;
    s.gate = gate;
    s.accent = accent;
    s.slide = slide;
    return s;
}

// A1 Acid House (A minor)
constexpr std::array<EngineStep, 16> kPresetA1 = {{
    st(9, 2, kGateStep, true, false, 0),
    st(9, 2, kGateStep, false, false, 0),
    st(0, 3, kGateStep, true, true, 0),
    st(9, 2, kGateStep, false, false, 0),
    st(9, 2, kGateStep, false, false, 1),
    st(4, 2, kGateStep, true, false, 0),
    st(9, 2, kRestStep, false, false, 0),
    st(7, 2, kGateStep, false, true, 0),
    st(9, 2, kGateStep, true, false, 0),
    st(9, 2, kTieStep, false, false, 0),
    st(0, 3, kGateStep, false, false, 0),
    st(9, 2, kGateStep, false, false, 0),
    st(4, 2, kGateStep, true, true, 0),
    st(2, 2, kGateStep, false, false, 0),
    st(9, 2, kGateStep, true, false, 0),
    st(9, 2, kRestStep, false, false, 0)
}};

// A2 Chicago Squelch (D minor)
constexpr std::array<EngineStep, 16> kPresetA2 = {{
    st(2, 2, kGateStep, true, false, 0),
    st(2, 2, kGateStep, false, false, 0),
    st(2, 3, kGateStep, false, true, 0),
    st(9, 2, kGateStep, false, false, 0),
    st(7, 2, kGateStep, true, false, 0),
    st(2, 2, kGateStep, false, false, 0),
    st(2, 2, kRestStep, false, false, 0),
    st(5, 2, kGateStep, true, true, 0),
    st(4, 2, kGateStep, false, false, 0),
    st(2, 2, kGateStep, true, false, 0),
    st(2, 2, kTieStep, false, false, 0),
    st(0, 2, kGateStep, false, false, 0),
    st(2, 2, kGateStep, true, false, 0),
    st(7, 2, kGateStep, false, false, 0),
    st(2, 3, kGateStep, true, true, 0),
    st(2, 2, kRestStep, false, false, 0)
}};

// A3 Berlin 303 (C minor motion)
constexpr std::array<EngineStep, 16> kPresetA3 = {{
    st(0, 2, kGateStep, true, false, 0),
    st(0, 2, kGateStep, false, true, 0),
    st(3, 2, kGateStep, true, false, 0),
    st(3, 2, kRestStep, false, false, 0),
    st(7, 1, kGateStep, true, false, 0),
    st(0, 2, kGateStep, false, false, 0),
    st(10, 1, kGateStep, false, true, 0),
    st(0, 2, kGateStep, true, false, 0),
    st(5, 2, kGateStep, false, false, 0),
    st(3, 2, kGateStep, true, true, 0),
    st(0, 2, kTieStep, false, false, 0),
    st(0, 2, kGateStep, false, false, 1),
    st(7, 2, kGateStep, true, false, 0),
    st(3, 2, kGateStep, false, false, 0),
    st(0, 2, kGateStep, true, true, 0),
    st(10, 1, kRestStep, false, false, 0)
}};

// A4 Hypnotic Arp (E minor arpeggio)
constexpr std::array<EngineStep, 16> kPresetA4 = {{
    st(4, 2, kGateStep, true, false, 0),
    st(7, 2, kGateStep, false, false, 0),
    st(11, 2, kGateStep, false, false, 0),
    st(4, 3, kGateStep, true, false, 0),
    st(4, 2, kGateStep, false, false, 0),
    st(7, 2, kGateStep, false, false, 0),
    st(11, 2, kGateStep, false, false, 0),
    st(4, 3, kGateStep, true, true, 0),
    st(4, 2, kGateStep, true, false, 0),
    st(7, 2, kGateStep, false, false, 0),
    st(11, 2, kGateStep, false, false, 0),
    st(4, 3, kGateStep, false, false, 0),
    st(2, 2, kGateStep, true, false, 0),
    st(6, 2, kGateStep, false, false, 0),
    st(9, 2, kGateStep, true, false, 0),
    st(4, 3, kRestStep, false, false, 0)
}};

void putU16(std::vector<char>& out, std::size_t off, std::uint16_t v) noexcept {
    out[off] = static_cast<char>(v & 0xFFu);
    out[off + 1u] = static_cast<char>((v >> 8u) & 0xFFu);
}

void putU32(std::vector<char>& out, std::size_t off, std::uint32_t v) noexcept {
    for (std::uint32_t i = 0; i < 4u; ++i) {
        out[off + i] = static_cast<char>((v >> (8u * i)) & 0xFFu);
    }
}

void putTag(std::vector<char>& out, std::size_t off, const char* tag) noexcept {
    for (std::size_t i = 0; i < 4u; ++i) {
        out[off + i] = tag[i];
    }
}

std::int16_t toPcm16(float x) noexcept {
    const double v = clampRange(static_cast<double>(x), -1.0, 1.0);
    const double scaled = (v < 0.0) ? v * 32768.0 : v * 32767.0;
    const long rounded = std::lround(scaled);
    return static_cast<std::int16_t>(std::clamp(rounded, -32768L, 32767L));
}

bool writeWavFile(const std::string& path, const std::vector<float>& left,
                  const std::vector<float>& right, std::uint32_t sampleRate) {
    if (path.empty()) {
        return false;
    }
    const std::size_t frames = std::min(left.size(), right.size());
    const std::size_t dataBytes = frames * 4u;
    if (dataBytes > static_cast<std::size_t>(0xFFFFFFFFu - 36u)) {
        return false;
    }
    std::vector<char> out(44u + dataBytes, 0);
    putTag(out, 0, "RIFF");
    putU32(out, 4, static_cast<std::uint32_t>(36u + dataBytes));
    putTag(out, 8, "WAVE");
    putTag(out, 12, "fmt ");
    putU32(out, 16, 16u);
    putU16(out, 20, 1u);
    putU16(out, 22, 2u);
    putU32(out, 24, sampleRate);
    putU32(out, 28, sampleRate * 4u);
    putU16(out, 32, 4u);
    putU16(out, 34, 16u);
    putTag(out, 36, "data");
    putU32(out, 40, static_cast<std::uint32_t>(dataBytes));
    for (std::size_t f = 0; f < frames; ++f) {
        const std::size_t base = 44u + f * 4u;
        putU16(out, base, static_cast<std::uint16_t>(toPcm16(left[f])));
        putU16(out, base + 2u, static_cast<std::uint16_t>(toPcm16(right[f])));
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return false;
    }
    file.write(out.data(), static_cast<std::streamsize>(out.size()));
    return static_cast<bool>(file);
}

}  // namespace

struct Deep303Engine::Impl {
    explicit Impl(double sr)
        : live(std::make_unique<Renderer>(sr))
        , sampleRate(sr) {
    }

    std::unique_ptr<Renderer> live;
    State shadow;
    SpscRing<EngineCommand, kEngineCommandCapacity> commands;
    double sampleRate;
    std::array<double, kTapCapacity> taps{};
    std::size_t tapCount = 0;
    double lastTap = 0.0;
};

Deep303Engine::Deep303Engine()
    : impl_(std::make_unique<Impl>(kDefaultRate)) {
    const EnginePattern first = presetPattern(0);
    impl_->live->state.pattern = first;
    impl_->shadow.pattern = first;
}

Deep303Engine::~Deep303Engine() = default;

void Deep303Engine::prepare(double sampleRate) {
    const double sr = clampRange(sampleRate, kMinRate, kMaxRate);
    impl_->sampleRate = sr;
    impl_->live->setSampleRate(sr);
}

void Deep303Engine::syncAudio(bool enabled,uint64_t run,double phase,double bpm,double swing) noexcept {
    impl_->live->align(enabled,run,phase,bpm,swing);
}
void Deep303Engine::renderBlock(float* left, float* right, std::size_t frames) noexcept {
    if (left == nullptr || right == nullptr) {
        return;
    }
    Impl& im = *impl_;
    EngineCommand cmd;
    while (im.commands.pop(cmd)) {
        im.live->applyCommand(cmd);
    }
    im.live->render(left, right, frames);
}

bool Deep303Engine::postCommand(const EngineCommand& command) noexcept {
    if (!impl_->commands.push(command)) {
        return false;
    }
    applyStateCommand(impl_->shadow, command);
    return true;
}

bool Deep303Engine::pollEvent(EngineEvent& event) noexcept {
    return impl_->live->events.pop(event);
}

bool Deep303Engine::postMidiMessage(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) noexcept {
    EngineCommand cmd;
    if (!decodeMidiMessage(status, data1, data2, cmd)) {
        return false;
    }
    return postCommand(cmd);
}

bool Deep303Engine::decodeMidiMessage(std::uint8_t status, std::uint8_t data1, std::uint8_t data2,
                                      EngineCommand& out) noexcept {
    out = EngineCommand{};
    if ((status & 0x80u) == 0u || status >= 0xF0u) {
        return false;
    }
    const std::uint8_t d1 = static_cast<std::uint8_t>(data1 & 0x7Fu);
    const std::uint8_t d2 = static_cast<std::uint8_t>(data2 & 0x7Fu);
    switch (status & 0xF0u) {
    case 0x90u:
        out.type = (d2 == 0u) ? EngineCommandType::NoteOff : EngineCommandType::NoteOn;
        out.note = d1;
        out.velocity = d2;
        return true;
    case 0x80u:
        out.type = EngineCommandType::NoteOff;
        out.note = d1;
        out.velocity = d2;
        return true;
    case 0xB0u: {
        EngineParam param = EngineParam::None;
        switch (d1) {
        case 71: param = EngineParam::Resonance; break;
        case 72: param = EngineParam::EnvMod; break;
        case 73: param = EngineParam::Decay; break;
        case 74: param = EngineParam::Cutoff; break;
        case 76: param = EngineParam::Accent; break;
        case 77: param = EngineParam::Overdrive; break;
        default: return false;
        }
        out.type = EngineCommandType::SetParam;
        out.param = param;
        out.value = static_cast<double>(d2) / 127.0;
        return true;
    }
    case 0xE0u: {
        const int raw = (static_cast<int>(d2) << 7) | static_cast<int>(d1);
        out.type = EngineCommandType::SetParam;
        out.param = EngineParam::PitchBend;
        out.value = static_cast<double>(raw - 8192) / 8192.0 * 2.0;
        return true;
    }
    default:
        return false;
    }
}

EngineMeters Deep303Engine::takeMeters() noexcept {
    return impl_->live->takeMeters();
}

std::size_t Deep303Engine::currentStep() const noexcept {
    return impl_->live->currentStep();
}

double Deep303Engine::tapTempo(double nowSeconds) noexcept {
    if (!std::isfinite(nowSeconds)) {
        return 0.0;
    }
    Impl& im = *impl_;
    if (im.tapCount > 0u && (nowSeconds - im.lastTap) > kTapTimeoutSec) {
        im.tapCount = 0;
    }
    if (im.tapCount == kTapCapacity) {
        for (std::size_t i = 1; i < kTapCapacity; ++i) {
            im.taps[i - 1u] = im.taps[i];
        }
        im.tapCount = kTapCapacity - 1u;
    }
    im.taps[im.tapCount] = nowSeconds;
    ++im.tapCount;
    im.lastTap = nowSeconds;
    if (im.tapCount < 2u) {
        return 0.0;
    }
    const double span = im.taps[im.tapCount - 1u] - im.taps[0];
    if (span <= 0.0) {
        return 0.0;
    }
    const double avg = span / static_cast<double>(im.tapCount - 1u);
    const double bpm = clampRange(60.0 / avg, kMinBpm, kMaxBpm);
    EngineCommand cmd;
    cmd.type = EngineCommandType::SetParam;
    cmd.param = EngineParam::Bpm;
    cmd.value = bpm;
    postCommand(cmd);
    return bpm;
}

EngineSnapshot Deep303Engine::snapshot() const {
    EngineSnapshot snap;
    const State& s = impl_->shadow;
    snap.pattern = s.pattern;
    snap.params = s.params;
    snap.playing = s.playing;
    snap.undoDepth = s.undoCount;
    snap.redoDepth = s.redoCount;
    return snap;
}

double Deep303Engine::sampleRate() const noexcept {
    return impl_->sampleRate;
}

bool Deep303Engine::exportWav(const std::string& path) const {
    if (path.empty()) {
        return false;
    }
    const State& s = impl_->shadow;
    const double rate = static_cast<double>(kEngineExportSampleRate);
    auto offline = std::make_unique<Renderer>(rate);
    offline->state.pattern = s.pattern;
    offline->state.params = s.params;
    offline->startTransport();

    const double bpm = clampRange(s.params.bpm, kMinBpm, kMaxBpm);
    const double stepSec = 60.0 / (bpm * 4.0);
    const double seconds = static_cast<double>(kExportLoops * s.pattern.length) * stepSec + kExportTailSec;
    const std::size_t total = static_cast<std::size_t>(std::ceil(seconds * rate));

    std::vector<float> left(total, 0.0f);
    std::vector<float> right(total, 0.0f);
    offline->render(left.data(), right.data(), total);
    return writeWavFile(path, left, right, kEngineExportSampleRate);
}

const char* Deep303Engine::presetName(std::size_t index) noexcept {
    static constexpr std::array<const char*, kEnginePresetCount> kNames = {
        "A1 Acid House",
        "A2 Chicago Squelch",
        "A3 Berlin 303",
        "A4 Hypnotic Arp"
    };
    if (index >= kEnginePresetCount) {
        return nullptr;
    }
    return kNames[index];
}

EnginePattern Deep303Engine::presetPattern(std::size_t index) noexcept {
    EnginePattern out;
    if (index >= kEnginePresetCount) {
        return out;
    }
    const std::array<EngineStep, 16>& src = (index == 0u) ? kPresetA1
                                          : (index == 1u) ? kPresetA2
                                          : (index == 2u) ? kPresetA3
                                                          : kPresetA4;
    out.length = kEngineMinSteps;
    for (std::size_t i = 0; i < kEngineMinSteps; ++i) {
        out.steps[i] = src[i];
    }
    return out;
}

EnginePattern Deep303Engine::randomPattern(std::uint64_t seed, std::size_t length) noexcept {
    EnginePattern out;
    out.length = std::clamp(length, kEngineMinSteps, kEngineMaxSteps);
    SplitMixState rng;
    rng.state = seed;
    for (std::size_t i = 0; i < out.length; ++i) {
        const std::uint64_t r = rng.next();
        EngineStep s;
        s.note = kAcidScale[static_cast<std::size_t>(r % 6u)];
        s.octave = ((r >> 8u) & 1u) != 0u ? 3u : 2u;
        const std::uint64_t g = (r >> 16u) % 100u;
        if (g < 78u) {
            s.gate = EngineGate::Gate;
        } else if (g < 90u) {
            s.gate = EngineGate::Tie;
        } else {
            s.gate = EngineGate::Rest;
        }
        if (i == 0u && s.gate == EngineGate::Rest) {
            s.gate = EngineGate::Gate;
        }
        s.accent = ((r >> 24u) % 100u) < 35u;
        s.slide = ((r >> 32u) % 100u) < 20u;
        s.octaveOffset = (((r >> 40u) % 10u) == 0u) ? static_cast<std::int8_t>(1) : static_cast<std::int8_t>(0);
        out.steps[i] = s;
    }
    return out;
}

}  // namespace deep303
