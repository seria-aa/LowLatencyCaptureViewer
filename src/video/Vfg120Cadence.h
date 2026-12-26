#pragma once

#include "video/InterpolationTimingPolicy.h"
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

namespace llcv::video {

constexpr bool UseAutoContentPairing(int autoCaptureRate, int connectedFps) {
    return autoCaptureRate == 60 && Near60(connectedFps);
}
constexpr bool SupportsVfg120Size(int width,int height) {
    return (width==1920 && height==1080) || (width==2560 && height==1440) ||
           (width==3840 && height==2160);
}

// The first capture of a new original opens its display group.
class Vfg120Cadence {
public:
    enum class Slot { Unlocked, UnstableInput, Native, Seed, Start, Original, Hold, Still, Prime };
    struct Plan {
        Slot slot = Slot::Unlocked;
        unsigned repeats = 0;
        bool pairedOriginal = false;
        int captureRate = 120;
        // A speculative endpoint needs a timebase, but is not a detected FPS.
        constexpr int InputFps() const { return repeats ? captureRate / static_cast<int>(repeats) : 0; }
        constexpr int SourceFps() const { return slot == Slot::Prime ? 0 : InputFps(); }
    };

    void Reset() { *this = {}; }

    Plan Observe(bool same, int64_t arrival, uint64_t sequence, int captureFps=120) {
        const int rate=VfgAutoCaptureRate(captureFps);
        if (!rate) { Reset(); return {}; }
        if (rate!=captureRate_) { Reset(); captureRate_=rate; }
        if (arrival <= 0 || !sequence) { Reset(); return {}; }
        if (sequence_ && (sequence <= sequence_ || sequence - sequence_ > 4 ||
            arrival <= arrival_ || arrival - arrival_ > 6'000'000/rate)) {
            Reset();
            captureRate_=rate;
            interrupted_ = true;
        }
        const bool contiguous = sequence_ && sequence == sequence_ + 1;
        arrival_ = arrival;
        sequence_ = sequence;
        // Device negotiation is nominal. Measure delivery over ~200 ms so a
        // jittery callback isn't mistaken for a rate change or a skipped image.
        const size_t window=rate==60 ? clock_.size()/2 : clock_.size();
        auto& old = clock_[clockIndex_];
        const bool fullWindow = old.sequence != 0;
        // Nominal 120 Hz alone is insufficient: if the renderer receives
        // only every other sample, timestamps per sequence number still look perfect.
        const auto steadySince = [&](const Stamp& start, size_t slots) {
            const auto periods=sequence-start.sequence;
            const auto elapsed=arrival-start.arrival;
            const int factor=120/rate;
            return periods<=slots+3 && elapsed>=int64_t(periods)*8'000*factor &&
                   elapsed<=int64_t(periods)*8'670*factor;
        };
        const bool clockOk = fullWindow && steadySince(old,window);
        // A slow start followed by a fast burst can average exactly 120 Hz.
        // Discard speculative votes from those intervals before they become usable.
        const size_t halfWindow=window/2;
        const auto& halfway=clock_[(clockIndex_+halfWindow)%window];
        const bool provisionalOk=fullWindow || !halfway.sequence || steadySince(halfway,halfWindow);
        old = {sequence, arrival};
        clockIndex_ = (clockIndex_ + 1) % window;
        if (fullWindow && !clockOk) {
            ForgetContent();
            interrupted_ = true;
            return {Slot::UnstableInput, 0};
        }
        if (!fullWindow) {
            // Count complete picture runs while measuring delivery, but never
            // lock a rate, seed an endpoint or hold an original on that evidence alone.
            if (contiguous && provisionalOk) ObservePicture(same, false);
            else ForgetContent();
            return {interrupted_ ? Slot::UnstableInput : Slot::Unlocked, 0};
        }
        interrupted_ = false;
        if (!contiguous) {
            // Never count the gap as a repeat. Keep the rate estimate, not
            // the endpoint: the first identifiable change must seed a new pair.
            if (!locked_ || resumeRepeat_) ForgetContent();
            run_ = 1;
            haveBoundary_ = pacedGroup_ = false;
            return {Slot::Original, locked_, false, rate};
        }
        return ObservePicture(same, true);
    }

private:
    static constexpr unsigned kStillRun = 13;
    static constexpr unsigned kLockVotes = 10;

    Plan ObservePicture(bool same, bool allowLock) {
        if (same) {
            if (run_ < kStillRun && ++run_ == kStillRun) {
                // Carry only a rate hint, never votes or a pre-pause endpoint.
                // The 120 Hz HDMI probe must always use full acquisition.
                const auto hint = captureRate_ == 60 && !misses_ ? locked_ : 0;
                ForgetContent();
                resumeRepeat_ = hint;
                run_ = kStillRun;
            }
            if (captureRate_ == 60 && run_ == kStillRun) return {Slot::Still, 0, false, captureRate_};
            // Keep the primed 30 fps endpoint through its one expected duplicate.
            // Never pace this capture: no midpoint has been submitted yet.
            if (resumeMatches_ == 1 && run_ <= resumeRepeat_)
                return {Slot::Original, 0, false, captureRate_};
            if (!locked_) return {};
            if (pacedGroup_ && locked_ == 4 && (run_ == 2 || run_ == 4))
                return {Slot::Hold, locked_, false, captureRate_};
            return {Slot::Original, locked_, pacedGroup_ && run_==1+locked_/2, captureRate_};
        }
        const unsigned length = haveBoundary_ ? run_ : 0;
        const auto prior = resumeMatches_ == 1 ? resumeRepeat_ : locked_;
        if (length) {
            runs_[voteIndex_] = length;
            voteIndex_ = (voteIndex_ + 1) % runs_.size();
            if (resumeRepeat_) {
                // The first matching interval only primes. The second can
                // generate. Require consecutive matches until full confidence.
                if (length != resumeRepeat_) {
                    locked_ = resumeRepeat_ = resumeMatches_ = 0;
                } else {
                    ++resumeMatches_;
                    if (resumeMatches_ >= 2) locked_ = length;
                    if (resumeMatches_ == kLockVotes) resumeRepeat_ = resumeMatches_ = 0;
                }
            } else if (locked_) {
                misses_ = length == locked_ ? 0 : misses_ + 1;
                if (misses_ >= 2 || std::count(runs_.begin(), runs_.end(), locked_) < 8) {
                    locked_ = 0;
                    misses_ = 0;
                }
            }
            if (allowLock && !locked_ && !resumeRepeat_ && (length == 1 || length == 2 || (length == 4 && captureRate_==120)) &&
                std::count(runs_.begin(), runs_.end(), length) >= kLockVotes)
                locked_ = length;
        }
        haveBoundary_ = true;
        run_ = 1;
        pacedGroup_ = locked_ > 1 && length == locked_ && prior == locked_;
        if (resumeMatches_ == 1) return {Slot::Prime, resumeRepeat_, false, captureRate_};
        if (!locked_) return {};
        if (locked_ == 1) {
            if(captureRate_==60&&(length!=1||prior!=1))return {Slot::Seed,locked_,false,captureRate_};
            return {Slot::Native, locked_, false, captureRate_};
        }
        return {pacedGroup_ ? Slot::Start : Slot::Seed, locked_, false, captureRate_};
    }

    void ForgetContent() {
        runs_ = {}; voteIndex_ = 0; run_ = 1; locked_ = misses_ = resumeRepeat_ = resumeMatches_ = 0;
        haveBoundary_ = pacedGroup_ = false;
    }
    struct Stamp { uint64_t sequence = 0; int64_t arrival = 0; };
    std::array<Stamp,24> clock_{};
    std::array<unsigned,12> runs_{};
    size_t clockIndex_ = 0, voteIndex_ = 0;
    int64_t arrival_ = 0;
    uint64_t sequence_ = 0;
    unsigned run_ = 1, locked_ = 0, misses_ = 0;
    unsigned resumeRepeat_ = 0, resumeMatches_ = 0;
    bool haveBoundary_ = false, pacedGroup_ = false, interrupted_ = false;
    int captureRate_ = 120;
};

// Immediate output has no vblank to space a generated image and its original.
// Carry the midpoint's submission phase to exactly one matching repeat. Never
// queue another frame or wait through the next 120 Hz capture to catch up.
class Vfg120ImmediatePacing {
public:
    void Reset() { originalAt_=0; }
    void Generated(int64_t arrival, int64_t present, int fps, int captureFps=120) {
        originalAt_=0;
        if (AdmitVfg120Midpoint(arrival,present,true,VfgAutoMidpointSlotUs(captureFps,fps))
            !=Vfg120Admission::Midpoint) return;
        originalAt_=present+HalfFrameUs(fps);
    }
    int64_t Take(const Vfg120Cadence::Plan& plan, int64_t arrival) {
        if (plan.slot==Vfg120Cadence::Slot::Hold) return 0;
        const auto target=originalAt_;
        Reset();
        if (!plan.pairedOriginal || arrival<=0 || target<=arrival) return 0;
        return (std::min)(target, arrival+1'000'000/plan.captureRate-kOriginalReserveUs);
    }
private:
    int64_t originalAt_=0;
};

// Borrowed until Commit; the caller keeps the capture sample alive and commits
// before the next comparison. Skip padding exactly as in the immediate path.
struct FrameReferenceCopy {
    uint8_t* dst = nullptr;
    const uint8_t* src = nullptr;
    size_t pitch = 0, width = 0, rows = 0;
    void Commit() noexcept {
        if (!dst) return;
        if (pitch == width) std::memcpy(dst, src, rows * width);
        else for (size_t r = 0; r < rows; ++r)
            std::memcpy(dst + r * width, src + r * pitch, width);
        *this = {};
    }
};

// Compare adjacent captures. Accumulating sub-threshold chroma steps against
// an older endpoint would turn a continuous 120 Hz fade into a false 60 Hz run.
class Vfg120FrameMatch {
public:
    enum class Layout { Rgb, Bgrx, Nv12, Yuy2, Uyvy, P010 };
    void Reset() { primed_ = false; }

    bool Observe(const uint8_t* data, size_t size, size_t pitch, size_t rowBytes,
                 size_t rows, bool& same, Layout layout = Layout::Rgb,
                 FrameReferenceCopy* pending = nullptr) {
        same = false;
        if (!data || !pitch || !rowBytes || !rows || pitch < rowBytes || rows > size / pitch ||
            (layout == Layout::Nv12 && (rows % 3 || rowBytes % 2)) ||
            (layout == Layout::P010 && (rows % 3 || rowBytes % 4 || pitch % 2)) ||
            ((layout == Layout::Bgrx || layout == Layout::Yuy2 || layout == Layout::Uyvy) && rowBytes % 4))
            return false;
        if (primed_ && rows == rows_ && rowBytes == rowBytes_ && pitch == pitch_ && layout == layout_ &&
            !VisibleChange(data, pitch, rowBytes, rows, layout)) {
            same = true;
            if (layout == Layout::Bgrx) {
                for (size_t r = 0; r < rows && same; ++r)
                    same = SameBgr(data + r * pitch, reference_.data() + r * rowBytes, rowBytes);
            } else if (layout != Layout::Rgb) {
                same = SameYuv(data, pitch, rowBytes, rows, layout);
            } else if (pitch == rowBytes) same = std::memcmp(data, reference_.data(), rows * rowBytes) == 0;
            else for (size_t r = 0; r < rows && same; ++r)
                same = std::memcmp(data + r * pitch, reference_.data() + r * rowBytes, rowBytes) == 0;
        }
        if (!same) {
            try { reference_.resize(rows * rowBytes); }
            catch (const std::bad_alloc&) { Reset(); return false; }
            FrameReferenceCopy copy{reference_.data(),data,pitch,rowBytes,rows};
            if (pending) *pending = copy;
            else copy.Commit();
        }
        rows_ = rows; rowBytes_ = rowBytes; pitch_ = pitch; layout_ = layout; primed_ = true;
        return true;
    }

private:
    // A difference can prove motion, never a repeat. Probe only visible
    // bytes (luma for YUV), then retain the full comparison on a miss.
    bool VisibleChange(const uint8_t* data, size_t pitch, size_t width, size_t rows, Layout layout) const {
        const size_t height = (layout == Layout::Nv12 || layout == Layout::P010) ? rows / 3 * 2 : rows;
        const size_t step = (width / 4) & ~size_t{3};
        if (!step || height < 4) return false;
        // Probe the high byte only. Low bits are checked in the full pass.
        const size_t offset = layout == Layout::Uyvy || layout == Layout::P010 ? 1 : 0;
        for (size_t part : {2u, 3u, 1u}) {
            const size_t y = (height / 4) * part;
            const auto* a = data + y * pitch + offset;
            const auto* b = reference_.data() + y * width + offset;
            if (a[2*step] != b[2*step] || a[step] != b[step] || a[3*step] != b[3*step])
                return true;
        }
        return false;
    }

    bool SameYuv(const uint8_t* data, size_t pitch, size_t width, size_t rows, Layout layout) {
        const bool wide = layout == Layout::P010;
        const size_t yRows = (layout == Layout::Nv12 || wide) ? rows / 3 * 2 : 0;
        const auto* ref = reference_.data();
        if (wide) {
            for (size_t y=0; y<yRows; ++y)
                if (!SameP010(data+y*pitch,ref+y*width,width)) return false;
        } else if (pitch == width && yRows) {
            if (std::memcmp(data, ref, width*yRows) != 0) return false;
        } else for (size_t y=0; y<yRows; ++y)
            if (std::memcmp(data+y*pitch, ref+y*width, width) != 0) return false;

        // A few isolated one-code chroma fluctuations can be capture noise.
        // Luma, stronger changes, neighbouring changes (including a thin edge)
        // and widespread colour changes must still count as a new frame.
        struct Point { size_t x, y, offset; };
        std::array<Point,8> spots;
        size_t count=0;
        unsigned rising=0, falling=0;
        for (size_t y=yRows; y<rows; ++y) {
            const auto* a=data+y*pitch;
            const auto* b=ref+y*width;
            if (wide ? SameP010(a,b,width) : std::memcmp(a,b,width)==0) continue;
            for (size_t i=0; i<width; i+=wide?2:1) {
                const int diff = wide ? Code(a+i)-Code(b+i) : int(a[i])-int(b[i]);
                if (!diff) continue;
                if ((layout==Layout::Yuy2 && i%2==0) || (layout==Layout::Uyvy && i%2!=0) ||
                    diff>1 || diff< -1 || count==spots.size())
                    return false;
                const size_t x=i/(layout==Layout::Nv12?2:4);
                const unsigned channel=1u<<(layout==Layout::Nv12?i%2:(i/2)%2);
                // Removing a faint dot here and adding it elsewhere is motion.
                (diff>0?rising:falling)|=channel;
                if (rising & falling) return false;
                for (size_t n=0;n<count;++n)
                    if (y-spots[n].y<=1 && (x>spots[n].x?x-spots[n].x:spots[n].x-x)<=1) return false;
                spots[count++]={x,y,i};
            }
        }
        // Everything else already matches. Exact repeats need no writes.
        for (size_t n=0;n<count;++n) {
            const auto& p=spots[n];
            std::memcpy(reference_.data()+p.y*width+p.offset,data+p.y*pitch+p.offset,wide?2:1);
        }
        return true;
    }
    static int Code(const uint8_t* p) { return (p[1]<<2) | (p[0]>>6); }
    static bool SameP010(const uint8_t* a, const uint8_t* b, size_t bytes) {
        // P010 stores the code in bits 15:6. Ignore unused bits without
        // allocating or converting a second image on the capture thread.
        size_t i=0;
#if defined(_M_X64) || defined(__SSE2__)
        for (; bytes-i>=16; i+=16) {
            const auto x=_mm_loadu_si128(reinterpret_cast<const __m128i*>(a+i));
            const auto y=_mm_loadu_si128(reinterpret_cast<const __m128i*>(b+i));
            const auto delta=_mm_srli_epi16(_mm_xor_si128(x,y),6);
            if (_mm_movemask_epi8(_mm_cmpeq_epi16(delta,_mm_setzero_si128()))!=0xffff) return false;
        }
#endif
        for (; i<bytes; i+=2) if (Code(a+i)!=Code(b+i)) return false;
        return true;
    }
    static bool SameBgr(const uint8_t* a, const uint8_t* b, size_t bytes) {
        size_t i=0;
#if defined(_M_X64) || defined(__SSE2__)
        for (; bytes-i >= 16; i+=16) {
            const auto eq=_mm_cmpeq_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(a+i)),
                                        _mm_loadu_si128(reinterpret_cast<const __m128i*>(b+i)));
            if ((_mm_movemask_epi8(eq) & 0x7777) != 0x7777) return false;
        }
#endif
        for (; i<bytes; i+=4) if (std::memcmp(a+i,b+i,3)!=0) return false;
        return true;
    }
    std::vector<uint8_t> reference_;
    size_t rows_ = 0, rowBytes_ = 0, pitch_ = 0;
    Layout layout_ = Layout::Rgb;
    bool primed_ = false;
};
}
