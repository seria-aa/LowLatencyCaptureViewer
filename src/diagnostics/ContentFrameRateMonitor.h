#pragma once

#include "settings/AppSettings.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace llcv::diagnostics {

inline uint64_t PackContentRateSample(uint32_t session, uint32_t tick, int rateTenths) {
    return (uint64_t(static_cast<uint16_t>(session)) << 48) |
        (uint64_t(tick) << 16) | static_cast<uint16_t>(rateTenths + 1);
}

// Diagnostic estimate, not a duplicate-drop decision. Compare the same rows
// every time (rotating rows would turn a static picture into apparent motion).
class ContentFrameRateMonitor {
public:
    static constexpr int kUnavailable = -1;
    // A nominal second at both 60 and 59.94 Hz without a rounding-induced
    // extra sample at the end of an otherwise stable 2:2 window.
    static constexpr int64_t kWindowUs = 990'000;
    static constexpr int64_t kMaxGapUs = 125'000;

    bool LastComparable() const { return lastComparable_; }
    bool LastSame() const { return lastSame_; }
    void ReserveSamples(size_t maximumRowBytes) { reference_.reserve(96 * maximumRowBytes); }

    void Reset() {
        previousArrival_ = 0;
        previousSequence_ = 0;
        windowStart_ = 0;
        changes_ = 0;
        rateTenths_ = kUnavailable;
        allocationFailed_ = false;
        lastComparable_ = false;
    }

    int Observe(const uint8_t* data, size_t size, size_t stride, int width, int height,
                settings::VideoPixelFormat format, int64_t arrivalUs, uint64_t sequence,
                unsigned windowAlignment = 1) {
        using settings::VideoPixelFormat;
        lastComparable_ = false;
        if (allocationFailed_) return kUnavailable;
        if (!data || arrivalUs <= 0 || !sequence || width <= 0 || height <= 0 ||
            width > 16384 || height > 16384) {
            Reset();
            return kUnavailable;
        }
        size_t rowBytes = static_cast<size_t>(width);
        size_t rows = static_cast<size_t>(height);
        switch (format) {
        case VideoPixelFormat::Nv12:
        case VideoPixelFormat::P010:
            if ((width | height) & 1) { Reset(); return kUnavailable; }
            rows += rows / 2;
            if (format == VideoPixelFormat::P010) rowBytes *= 2;
            break;
        case VideoPixelFormat::Uyvy:
        case VideoPixelFormat::Yuy2:
            if (width & 1) { Reset(); return kUnavailable; }
            rowBytes *= 2; break;
        case VideoPixelFormat::Rgb24: rowBytes *= 3; break;
        case VideoPixelFormat::Rgb32: rowBytes *= 4; break;
        default: Reset(); return kUnavailable;
        }
        if (stride < rowBytes || rows > size / stride ||
            (format == VideoPixelFormat::P010 && (stride & 1))) {
            Reset();
            return kUnavailable;
        }
        const bool discontinuity = !previousArrival_ || arrivalUs <= previousArrival_ ||
            arrivalUs - previousArrival_ > kMaxGapUs || sequence != previousSequence_ + 1 ||
            format != format_ || stride != stride_ || width != width_ || height != height_;
        previousArrival_ = arrivalUs;
        previousSequence_ = sequence;
        format_ = format; stride_ = stride; width_ = width; height_ = height;
        if (discontinuity) {
            windowStart_ = arrivalUs;
            windowSequence_ = sequence;
            changes_ = 0;
            rateTenths_ = kUnavailable;
            sampleRows_ = 0;
            AddPlane(0, height, 64, stride);
            if (rows > static_cast<size_t>(height))
                AddPlane(height, height / 2, 32, stride);
            try { reference_.resize(rowBytes * sampleRows_); }
            catch (const std::bad_alloc&) { allocationFailed_ = true; return kUnavailable; }
            Copy(data, rowBytes);
            return kUnavailable;
        }
        lastComparable_ = true;
        lastSame_ = true;
        for (size_t row = 0; row < sampleRows_; ++row) {
            if (!SameRow(data + offsets_[row], reference_.data() + row * rowBytes, rowBytes, format)) {
                lastSame_ = false;
                ++changes_;
                Copy(data, rowBytes);
                break;
            }
        }
        if (const auto elapsed = arrivalUs - windowStart_; elapsed >= kWindowUs &&
            (windowAlignment <= 1 || (sequence - windowSequence_) % windowAlignment == 0)) {
            const auto rounded = (changes_ * 10'000'000 + elapsed / 2) / elapsed;
            rateTenths_ = static_cast<int>((std::min)(rounded, int64_t{9999}));
            windowStart_ = arrivalUs;
            windowSequence_ = sequence;
            changes_ = 0;
        }
        return rateTenths_;
    }

private:
    std::array<size_t, 96> offsets_{};
    size_t sampleRows_ = 0;
    void AddPlane(int first, int rows, int limit, size_t stride) {
        const int n = (std::min)(rows, limit);
        for (int i = 0; i < n; ++i)
            offsets_[sampleRows_++] = size_t(first + (n > 1 ? i * (rows - 1) / (n - 1) : 0)) * stride;
    }
    void Copy(const uint8_t* data, size_t rowBytes) {
        for (size_t row = 0; row < sampleRows_; ++row)
            std::memcpy(reference_.data() + row * rowBytes, data + offsets_[row], rowBytes);
    }

    static bool SameRow(const uint8_t* a, const uint8_t* b, size_t bytes,
                        settings::VideoPixelFormat format) {
        using settings::VideoPixelFormat;
        if (std::memcmp(a, b, bytes) == 0) return true;
        if (format == VideoPixelFormat::Rgb24) return false;
        size_t i = 0;
        if (format == VideoPixelFormat::Rgb32) {
#if defined(_M_X64) || defined(__SSE2__)
            const auto mask = _mm_set1_epi32(0x00ffffff);
            const auto zero = _mm_setzero_si128();
            for (; bytes - i >= 16; i += 16) {
                const auto x = _mm_loadu_si128(reinterpret_cast<const __m128i*>(a + i));
                const auto y = _mm_loadu_si128(reinterpret_cast<const __m128i*>(b + i));
                const auto delta = _mm_and_si128(_mm_xor_si128(x, y), mask);
                if (_mm_movemask_epi8(_mm_cmpeq_epi8(delta, zero)) != 0xffff)
                    return false;
            }
#endif
            for (; i < bytes; i += 4)
                if (std::memcmp(a + i, b + i, 3) != 0) return false;
            return true;
        }
        // Tolerate small capture-code noise, not large differences in a
        // small region. P010 comparisons use the ten significant bits.
        constexpr int tolerance = 3;
        if (format == VideoPixelFormat::P010) {
#if defined(_M_X64) || defined(__SSE2__)
            const auto limit = _mm_set1_epi16(tolerance);
            const auto zero = _mm_setzero_si128();
            for (; bytes - i >= 16; i += 16) {
                const auto x = _mm_srli_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(a + i)), 6);
                const auto y = _mm_srli_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(b + i)), 6);
                const auto delta = _mm_or_si128(_mm_subs_epu16(x, y), _mm_subs_epu16(y, x));
                if (_mm_movemask_epi8(_mm_cmpeq_epi16(_mm_subs_epu16(delta, limit), zero)) != 0xffff)
                    return false;
            }
#endif
            for (; i < bytes; i += 2) {
                const int delta = ((a[i + 1] << 2) | (a[i] >> 6)) -
                                  ((b[i + 1] << 2) | (b[i] >> 6));
                if (delta < -tolerance || delta > tolerance) return false;
            }
            return true;
        }
#if defined(_M_X64) || defined(__SSE2__)
        const auto limit = _mm_set1_epi8(tolerance);
        const auto zero = _mm_setzero_si128();
        for (; bytes - i >= 16; i += 16) {
            const auto x = _mm_loadu_si128(reinterpret_cast<const __m128i*>(a + i));
            const auto y = _mm_loadu_si128(reinterpret_cast<const __m128i*>(b + i));
            const auto delta = _mm_or_si128(_mm_subs_epu8(x, y), _mm_subs_epu8(y, x));
            if (_mm_movemask_epi8(_mm_cmpeq_epi8(_mm_subs_epu8(delta, limit), zero)) != 0xffff)
                return false;
        }
#endif
        for (; i < bytes; ++i) {
            const int delta = int(a[i]) - int(b[i]);
            if (delta < -tolerance || delta > tolerance) return false;
        }
        return true;
    }

    std::vector<uint8_t> reference_;
    settings::VideoPixelFormat format_ = settings::VideoPixelFormat::Auto;
    size_t stride_ = 0;
    int width_ = 0, height_ = 0;
    int64_t previousArrival_ = 0, windowStart_ = 0, changes_ = 0;
    uint64_t previousSequence_ = 0;
    uint64_t windowSequence_ = 0;
    int rateTenths_ = kUnavailable;
    bool allocationFailed_ = false;
    bool lastComparable_ = false, lastSame_ = false;
};

} // namespace llcv::diagnostics
