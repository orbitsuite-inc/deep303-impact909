#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include "refill.h"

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

// Render callback. Fills interleaved stereo float samples (L,R,L,R,...) for
// exactly `frames` frames. It is invoked from the driver thread and must not
// allocate, block indefinitely, or throw.
using WaveOutRenderFn = void (*)(void* context, float* interleaved, std::size_t frames) noexcept;

// WASAPI shared event rendering with a 10 ms WinMM fallback.
// The worker owns its COM objects. Control methods run on the UI thread.
class WaveOutDriver {
public:
    static constexpr std::uint32_t kSampleRate = 44100u;
    static constexpr std::uint16_t kChannels = 2u;
    static constexpr std::uint16_t kBitsPerSample = 16u;
    static constexpr std::size_t kBufferCount = 4;
    static constexpr std::size_t kFramesPerBuffer = 441;
    static constexpr std::size_t kSamplesPerBuffer = kFramesPerBuffer * kChannels;

    WaveOutDriver() noexcept = default;
    ~WaveOutDriver();

    WaveOutDriver(const WaveOutDriver&) = delete;
    WaveOutDriver& operator=(const WaveOutDriver&) = delete;

    // Opens the default output device and prepares all buffers. Returns true on
    // success (or if already open). Does not start playback.
    bool open(WaveOutRenderFn render, void* context) noexcept;

    // Primes every buffer with rendered audio and starts streaming. Returns true
    // when playback is running.
    bool start() noexcept;

    // Stops streaming, cancels queued buffers and waits for all of them to be
    // returned by the driver. Safe to call when not running.
    void stop() noexcept;

    // Stops playback if needed, unprepares buffers and closes the device.
    void close() noexcept;

    bool isOpen() const noexcept;
    bool isRunning() const noexcept;

    // Approximate output latency contributed by the buffer ring, in frames.
    std::size_t latencyFrames() const noexcept;

    // Human-readable description of the most recent failure (empty on success).
    const char* lastError() const noexcept;

    // Clamping, NaN-safe float to int16 conversion. Negative values scale by
    // 32768 and positive values by 32767 so full scale maps onto the int16 range.
    static void convertToInt16(const float* src, std::int16_t* dst, std::size_t count) noexcept;

    double queuedSeconds() const {return queued_;}
    int measured() const {return measured_.load();}
    bool wasapi() const {return wasapi_.load();}
private:
    std::atomic<bool> wasapi_{false};
    std::atomic<int> measured_{0};
    double queued_=0;
    StreamMeter fallbackMeter_{};
#ifdef _WIN32
    HANDLE worker_=nullptr,quit_=nullptr,ready_=nullptr;
    static DWORD WINAPI threadEntry(void*);
    void stream();
    void joinWorker();
    bool openFallback(WaveOutRenderFn render,void* context) noexcept;
#endif
#ifdef _WIN32
    void fillSlot(std::size_t slot) noexcept;
    void onBufferDone(WAVEHDR* header) noexcept;
    void drainAndReset() noexcept;
    void releaseHeaders() noexcept;
    static void CALLBACK waveOutProc(HWAVEOUT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR);
#endif

    bool open_ = false;
    std::atomic<bool> running_{false};
    WaveOutRenderFn render_ = nullptr;
    void* context_ = nullptr;
    const char* error_ = "waveOut driver not opened";
    std::mutex renderMutex_;

#ifdef _WIN32
    HWAVEOUT device_ = nullptr;
    std::array<WAVEHDR, kBufferCount> headers_{};
    std::array<std::int16_t, kSamplesPerBuffer * kBufferCount> pcm_{};
    std::array<float, kSamplesPerBuffer * kBufferCount> floats_{};
    std::atomic<std::size_t> inFlight_{0};
    std::size_t preparedCount_ = 0;
#endif
};

}  // namespace deep303
