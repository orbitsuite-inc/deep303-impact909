#pragma once

#include <cstdint>

#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
#define DEEP303_HAS_MXCSR 1
#include <xmmintrin.h>
#endif

namespace deep303 {

// RAII guard that enables flush-to-zero (FTZ) and denormals-are-zero (DAZ)
// in the calling thread's MXCSR register on x86/x64 and restores the previous
// floating-point control state on destruction. On other architectures the
// guard is a portable no-op. Construct it on the thread that runs the DSP
// (the audio thread), since MXCSR is per-thread state.
class DenormalGuard {
public:
    static constexpr std::uint32_t kFlushToZeroBit = 0x8000u;
    static constexpr std::uint32_t kDenormalsAreZeroBit = 0x0040u;

    DenormalGuard() noexcept
        : saved_(0u)
        , active_(false) {
#if defined(DEEP303_HAS_MXCSR)
        saved_ = static_cast<std::uint32_t>(_mm_getcsr());
        const std::uint32_t wanted = saved_ | kFlushToZeroBit | kDenormalsAreZeroBit;
        _mm_setcsr(static_cast<unsigned int>(wanted));
        const std::uint32_t now = static_cast<std::uint32_t>(_mm_getcsr());
        active_ = ((now & kFlushToZeroBit) != 0u) && ((now & kDenormalsAreZeroBit) != 0u);
#endif
    }

    ~DenormalGuard() noexcept {
#if defined(DEEP303_HAS_MXCSR)
        _mm_setcsr(static_cast<unsigned int>(saved_));
#endif
    }

    DenormalGuard(const DenormalGuard&) = delete;
    DenormalGuard& operator=(const DenormalGuard&) = delete;
    DenormalGuard(DenormalGuard&&) = delete;
    DenormalGuard& operator=(DenormalGuard&&) = delete;

    // True when FTZ and DAZ were successfully engaged by this guard.
    // Always false on architectures without MXCSR (portable no-op fallback).
    bool active() const noexcept {
        return active_;
    }

private:
    std::uint32_t saved_;
    bool active_;
};

} // namespace deep303
