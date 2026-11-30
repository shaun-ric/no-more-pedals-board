#pragma once

#include <cstdint>
#include <cstring>

// Finds samples that must never travel further down the rig: NaN, infinity, or anything louder than +80 dBFS
// (1.0e4), which no healthy node produces. One such sample reaching an output limiter used to leave that output
// stuck at full-scale DC until the app restarted (README section 43).
//
// The test works on the bits of each sample, not on floating-point comparisons, so it gives the same answer
// whatever floating-point compiler options are used (a "fast math" option may assume NaN never happens and
// remove a comparison-based check). It is branch-free and costs one integer compare per sample: safe on the
// audio thread (no allocation, no lock).
namespace sampleguard
{
    // The bit pattern of 1.0e4f with the sign removed. Every NaN and infinity is above it too.
    constexpr std::uint32_t limitBits = 0x461C4000u;

    inline bool isBad (float x) noexcept
    {
        std::uint32_t bits;
        std::memcpy (&bits, &x, sizeof bits);
        return (bits & 0x7FFFFFFFu) > limitBits;
    }

    // True if every one of the n samples is fine.
    inline bool allGood (const float* x, int n) noexcept
    {
        std::uint32_t bad = 0;
        for (int i = 0; i < n; ++i)
        {
            std::uint32_t bits;
            std::memcpy (&bits, x + i, sizeof bits);
            bad |= (std::uint32_t) ((bits & 0x7FFFFFFFu) > limitBits);
        }
        return bad == 0;
    }
}
