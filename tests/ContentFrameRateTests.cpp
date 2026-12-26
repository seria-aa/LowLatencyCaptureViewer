#include "diagnostics/ContentFrameRateMonitor.h"
#include "capture/AdaptiveCaptureSession.h"
#include "video/HdmiAutoCaptureProbe.h"
#include "video/Vfg120Cadence.h"
#include "video/InterpolationPresenter.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string_view>

using llcv::diagnostics::ContentFrameRateMonitor;
using llcv::settings::VideoPixelFormat;

namespace {
void Require(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "%s\n", what); std::exit(1); }
}

void CheckAutoStartup(bool checkBound) {
    using llcv::video::Vfg120Cadence;
    using Slot=Vfg120Cadence::Slot;
    for (int repeat : {2,4}) for (int phase=0; phase<repeat; ++phase) {
        Vfg120Cadence c;
        int seed=-1, first=-1;
        for (int i=0;i<120;++i) {
            auto p=c.Observe(i && (i+phase)%repeat!=0,1'000'000LL+i*1'000'000LL/120,i+1);
            if (i<24) Require(!p.SourceFps() && p.slot==Slot::Unlocked,
                               "no visible plan before the full delivery window");
            if (p.slot==Slot::Seed && seed<0) seed=i;
            if (p.slot==Slot::Start) { first=i; break; }
        }
        Require(seed>=24 && first==seed+repeat,"fresh seed must precede first request by one source period");
        if (checkBound) Require(seed <= (std::max)(24,11*repeat)+repeat-1,
                                "content votes overlap clock acquisition at every starting phase");
        std::printf("%d fps phase %d: seed %.1f ms; first midpoint request %.1f ms\n",
                    120/repeat,phase,seed*1000./120,first*1000./120);
    }
    // Interrupt provisional evidence just before the first trusted window.
    for (int gap : {1,8}) {
        Vfg120Cadence c;
        for (int i=0;i<23;++i) c.Observe(i%2!=0,1'000'000LL+i*1'000'000LL/120,i+1);
        int resumed=23+gap;
        for (int j=0;j<64;++j) {
            int i=resumed+j;
            auto p=c.Observe(j%2!=0,1'000'000LL+i*1'000'000LL/120,i+1);
            if (j<20) Require(!p.SourceFps(),"a gap must discard provisional picture votes");
            if (j>=28) Require(p.SourceFps()==60,"clean evidence after the gap reacquires 60 fps");
        }
    }
    Vfg120Cadence badClock;
    for (int i=0;i<25;++i) {
        auto p=badClock.Observe(i%2!=0,1'000'000LL+i*10'000,i+1);
        Require(!p.SourceFps(),"reject provisional votes when first complete clock window is invalid");
    }
    for (int i=1;i<=12;++i) {
        auto p=badClock.Observe(i%2!=0,1'240'000LL+i*1'000'000LL/120,i+25);
        Require(!p.SourceFps(),"do not carry pre-rejection votes into recovery");
    }
    Vfg120Cadence burst;
    for(int i=0;i<=48;++i) {
        const auto t=i<=12?i*10'000LL:i<=24?120'000LL+(i-12)*1'000'000LL/150:
                                           200'000LL+(i-24)*1'000'000LL/120;
        auto p=burst.Observe(i%2!=0,1'000'000+t,i+1);
        if(i<=32) Require(!p.SourceFps(),"100 then 150 Hz must not acquire on a coincidental 120 Hz average");
    }
    for(int cut=20;cut<=28;++cut) for(int unsupported : {1,3}) {
        Vfg120Cadence c;
        for(int i=0;i<84;++i) {
            const bool same=i<cut ? i%2!=0 : (i-cut)%unsupported!=0;
            const auto p=c.Observe(same,1'000'000LL+i*1'000'000LL/120,i+1);
            if(i>=cut+unsupported)
                Require(p.slot!=Slot::Start && p.slot!=Slot::Hold,
                        "startup votes must not pace native 120 or unsupported 40 after a switch");
        }
    }
}

void TestVfgAutoCadence() {
    using llcv::video::Vfg120Cadence;
    using Slot=Vfg120Cadence::Slot;
    Require(llcv::video::Near120(119)&&llcv::video::Near120(120)&&
            !llcv::video::Near120(60)&&!llcv::video::Near120(144), "only the 120Hz mode is selected");
    auto tick=[](int i,int hz=120){return 1'000'000LL+int64_t(i)*1'000'000/hz;};
    using llcv::video::AdmitVfg120Midpoint;
    using Admission=llcv::video::Vfg120Admission;
    Require(AdmitVfg120Midpoint(tick(0),tick(0)+8332,true)==Admission::Midpoint &&
            AdmitVfg120Midpoint(tick(0),tick(0)+8333,true)==Admission::Expired &&
            AdmitVfg120Midpoint(tick(0),tick(0)+10000,true)==Admission::Expired,
            "a ready midpoint can still lose its slot before Present");
    Require(AdmitVfg120Midpoint(tick(0),tick(0)+4000,false)==Admission::Cancelled &&
            AdmitVfg120Midpoint(tick(0),tick(0)+10000,false)==Admission::Cancelled &&
            AdmitVfg120Midpoint(0,0,true)==Admission::Expired &&
            AdmitVfg120Midpoint(tick(1),tick(0),true)==Admission::Expired,
            "new user intent or invalid timestamp must not present an old midpoint");
    for(int repeat:{2,4}){
        Vfg120Cadence c;
        llcv::video::Vfg120ImmediatePacing pacing;
        for(int i=0;i<360;++i){
            auto p=c.Observe(i%repeat!=0,tick(i),i+1);
            auto target=pacing.Take(p,tick(i));
            if(i>=120){
                const bool original=i%repeat==repeat/2;
                Require(p.pairedOriginal==original,"only the intact group's matching original is paced");
                Require(original ? std::abs(target-(tick(i)+3500))<=1 : target==0,
                    "immediate originals retain midpoint phase for both 60 and 120 fps output");
            }
            if(p.slot==Slot::Start)pacing.Generated(tick(i),tick(i)+3500,p.SourceFps());
        }
        for(auto interrupted:{Slot::Seed,Slot::Unlocked,Slot::Original,Slot::Native,Slot::UnstableInput}){
            pacing.Generated(tick(0),tick(0)+7000,60);
            Require(!pacing.Take({interrupted,2},tick(1))&&!pacing.Take({Slot::Original,2,true},tick(2)),
                "no inherited delay across fallback, missing sample, or mode switch");
        }
        pacing.Generated(tick(0),tick(0)+8100,60);
        Require(pacing.Take({Slot::Original,2,true},tick(1))==tick(1)+7333,"cap delay before next capture");
        pacing.Generated(tick(0),tick(0)+9000,60);
        Require(!pacing.Take({Slot::Original,2,true},tick(1)),"missed midpoint cannot delay original playback");
    }
    for (int period : {8333,8342}) for(int repeat : {1,2,3,4,5,120}){
        Vfg120Cadence c;
        int starts=0, holds=0;
        for(int i=0;i<480;++i){
            const auto p=c.Observe(i%repeat!=0,1'000'000LL+int64_t(i)*period+(i%2?2300:-2300),i+1);
            if(repeat==3||repeat>4){Require(p.slot==Slot::Unlocked,"unsupported cadence never interpolates");continue;}
            if(i<240)continue;
            Require(p.SourceFps()==120/repeat,"stable delivery tolerates alternating callback jitter");
            auto expected=repeat==1?Slot::Native:i%repeat==0?Slot::Start:
                repeat==4&&(i%repeat)%2==1?Slot::Hold:Slot::Original;
            Require(p.slot==expected,"correct per-slot output after lock");
            starts+=p.slot==Slot::Start; holds+=p.slot==Slot::Hold;
        }
        Require(starts==(repeat==4?60:repeat==2?120:0)&&holds==(repeat==4?120:0),
                "2 seconds of midpoint requests, holds and passthrough");
    }
    for(int hz : {80,90,100,144,200}) for(int repeat : {1,2,4}){
        Vfg120Cadence c;
        for(int i=0;i<360;++i)
            Require(!c.Observe(i%repeat!=0,tick(i,hz),i+1).SourceFps(),"reject false negotiated 120 Hz");
    }
    // Model the actual endpoints presented to the backend: Seed and Start cache the
    // current distinct image. A duplicate or a skipped sample is not an endpoint.
    for(int repeat : {1,2,4}) for(int skipCapture : {0,1}){
        Vfg120Cadence c;
        int pixel=0,prev=-1,endpoint=-1,starts=0;
        for(int i=0;i<1440;++i){
            const bool drop=i>=240 && (i-240)%(12*repeat)==0;
            if(i%repeat==0 && (!drop||skipCapture))++pixel;
            if(skipCapture&&drop)continue;
            auto p=c.Observe(prev==pixel,tick(i),i+1);prev=pixel;
            if(i<240)continue;
            Require(p.SourceFps()==120/repeat,"isolated or periodic drop preserves prior estimate");
            if(p.slot==Slot::Start){
                Require(endpoint>=0&&i-endpoint==repeat,"never generate across a missing endpoint");
                ++starts;
            }
            if(p.slot==Slot::Start||p.slot==Slot::Seed)endpoint=i;
            if(i==240+2*repeat&&repeat>1)
                Require(p.slot==Slot::Start,"first complete pair after the gap is immediately eligible");
        }
        if(repeat>1)Require(starts==(1200/repeat/12)*10,"only the missing and spanning pair are skipped");
        else Require(!starts,"native 120 with occasional drops never interpolates");
    }
    for(int repeat : {2,4}){
        Vfg120Cadence c;
        int pixel=0,prev=-1,starts=0;
        for(int i=0;i<1200;++i){
            if(i%repeat==0&&(i/repeat)%12!=0)++pixel;
            const auto p=c.Observe(prev==pixel,tick(i),i+1);prev=pixel;
            starts+=i>=240&&p.slot==Slot::Start;
        }
        Require(starts>=(960/repeat)*3/4,"cold start acquires despite recurring drops");
    }
    // Drop one or two callbacks at each possible phase, including duplicate
    // slots. Compare against the last frame actually observed, not the lost one.
    for(int repeat:{2,4})for(int phase=0;phase<repeat;++phase)for(int missing:{1,2}){
        Vfg120Cadence c;
        int prev=-1, endpoint=-1, resumed=-1;
        const int first=240+phase;
        for(int i=0;i<300;++i){
            if(i>=first&&i<first+missing)continue;
            const auto p=c.Observe(i/repeat==prev,tick(i),i+1);
            prev=i/repeat;
            if(p.slot==Slot::Start){
                Require(i-endpoint==repeat,"every request has adjacent original endpoints");
                if(i>=first){
                    Require(endpoint>first,"do not use the endpoint from before a capture gap");
                    if(resumed<0)resumed=i;
                }
            }
            if(p.slot==Slot::Seed||p.slot==Slot::Start)endpoint=i;
        }
        Require(resumed>0&&resumed<=first+missing+2*repeat,"capture loss does not restart acquisition");
    }
    Vfg120Cadence mixed;
    for(int repeat:{1,2,4}){
        Vfg120Cadence loss;
        for(int i=0;i<240;++i)loss.Observe(i%repeat!=0,tick(i),i+1);
        for(int i=240;i<1440;i+=2){
            const auto p=loss.Observe(false,tick(i),i+1);
            if(i>=248)Require(p.slot==Slot::UnstableInput&&!p.SourceFps(),
                "sustained capture loss clears stale FPS and only presents originals");
        }
        bool seeded=false;
        for(int i=1440;i<1680;++i){
            const auto p=loss.Observe(i%repeat!=0,tick(i),i+1);
            if(p.slot==Slot::Seed)seeded=true;
            if(p.slot==Slot::Start)Require(seeded,"after loss a fresh endpoint must precede generation");
            if(i>=1560)Require(p.SourceFps()==120/repeat,"fresh continuous samples restore the correct cadence");
        }
    }
    int seq=0;
    for(int repeat : {2,4,3,1,4,1,2}){
        int endpoint=-1;
        for(int j=0;j<240;++j,++seq){
            const auto p=mixed.Observe(j%repeat!=0,tick(seq),seq+1);
            if(j>=repeat && (repeat==3||repeat==1))
                Require(p.slot!=Slot::Start&&p.slot!=Slot::Hold,"no generation or holds on changed native/40 fps frames");
            if(j>=120)Require(p.SourceFps()==(repeat==3?0:120/repeat),"stable real switch reacquired");
            if(j>0&&p.slot==Slot::Start)
                Require(endpoint>=0&&j-endpoint==repeat,"rate changes never join incompatible endpoints");
            if(p.slot==Slot::Seed||p.slot==Slot::Start)endpoint=j;
        }
    }
    for(int i=0;i<200;++i,++seq){
        auto p=mixed.Observe(true,tick(seq),seq+1);
        if(i>16)Require(p.slot==Slot::Unlocked,"no rate inferred from a static screen");
    }
    Require(mixed.Observe(false,tick(seq),seq+1).slot==Slot::Unlocked,"never bridge pause and resume");
    llcv::video::Vfg120FrameMatch exact;
    uint8_t image[16]{};
    bool same=false;
    const auto observe=[&]{ return exact.Observe(image,sizeof(image),8,7,2,same); };
    Require(observe()&&!same,"first frame cannot be duplicate");
    image[7]=45;image[15]=85;
    Require(observe()&&same,"ignore padded bytes");
    image[14]=1;
    Require(observe()&&!same,"one changed active byte is not a duplicate");
    Require(observe()&&same,"compare the copied new reference");
    llcv::video::FrameReferenceCopy pending;
    ++image[1];
    Require(exact.Observe(image,sizeof(image),8,7,2,same,
        llcv::video::Vfg120FrameMatch::Layout::Rgb,&pending)&&!same&&pending.dst,"schedule changed rows");
    pending.Commit();
    pending.Commit();
    image[7]++;
    Require(!pending.dst&&observe()&&same,"deferred reference ignores padding and commits once");
    Require(!exact.Observe(image,15,8,7,2,same),"reject a short frame");
    exact.Reset();
    Require(observe()&&!same,"reset clears the pixel reference");
    uint8_t bgrx[24]{};
    using Layout=llcv::video::Vfg120FrameMatch::Layout;
    // Sparse probes can reject a repeat, but cannot accept one. Exercise
    // the probed bytes and changes outside them, with padded input rows.
    for(auto layout:{Layout::Rgb,Layout::Bgrx,Layout::Nv12,Layout::Yuy2,Layout::Uyvy}){
        constexpr size_t width=68, pitch=76, height=16;
        const auto rows=layout==Layout::Nv12?height*3/2:height;
        std::vector<uint8_t> data(rows*pitch,80);
        auto sample=[&]{return exact.Observe(data.data(),data.size(),pitch,width,rows,same,layout);};
        exact.Reset();
        Require(sample()&&!same,"prime probe input");
        for(size_t x:{16u,32u,48u}){
            const auto i=12*pitch+x;
            if(layout==Layout::Bgrx)++data[i+3];
            if(layout==Layout::Yuy2)++data[i+1];
            if(layout==Layout::Uyvy)++data[i];
            if(layout==Layout::Nv12)++data[height*pitch+x];
            ++data[12*pitch+width];
            Require(sample()&&same,"ignore X, padding and isolated chroma noise");
            ++data[i+(layout==Layout::Uyvy)];
            Require(sample()&&!same&&sample()&&same,"visible probe change updates the reference");
        }
        ++data[(height-1)*pitch+width-4+(layout==Layout::Uyvy)];
        Require(sample()&&!same,"a single unsampled pixel still counts as motion");
    }
    auto colour=[&]{return exact.Observe(bgrx,sizeof(bgrx),24,20,1,same,Layout::Bgrx);};
    Require(colour()&&!same,"new BGRX layout starts a new reference");
    for(int x=3;x<20;x+=4)bgrx[x]=255;
    bgrx[22]=19;
    Require(colour()&&same,"BGRX X bytes and row padding have no visible content");
    for(int index:{0,5,10,17}){
        ++bgrx[index];Require(colour()&&!same,"one visible change survives SIMD and tail comparison");
    }
    for(auto layout:{Layout::Nv12,Layout::Yuy2,Layout::Uyvy}){
        constexpr size_t width=64, pitch=68;
        const bool planar=layout==Layout::Nv12;
        const size_t rows=planar?6:4, yByte=layout==Layout::Uyvy?1:0;
        const size_t cByte=planar?4*pitch:layout==Layout::Yuy2?1:0;
        const size_t cStep=planar?2:4;
        std::vector<uint8_t> data(rows*pitch,90);
        auto observeYuv=[&]{return exact.Observe(data.data(),data.size(),pitch,width,rows,same,layout);};
        for(int repeat:{1,2,3,4}){
            Vfg120Cadence c;
            exact.Reset();
            for(int i=0;i<360;++i){
                data[yByte]=uint8_t(i/repeat);
                data[cByte]=uint8_t(100+i%2);
                data[width]=uint8_t(i);
                Require(observeYuv(),"valid padded YUV image");
                auto p=c.Observe(same,tick(i),i+1);
                if(i>=120)Require(p.SourceFps()==(repeat==3?0:120/repeat),
                    "isolated chroma noise neither turns 30/60 into 120 nor enables interpolation on 40/120");
            }
        }
        // Start cold or with an established 30/60 lock. A genuine 120 Hz
        // chroma ramp must not create new endpoints every other capture.
        for(int initialRepeat:{0,2,4}){
            Vfg120Cadence c;
            exact.Reset();
            std::fill(data.begin(),data.end(),uint8_t(90));
            for(int i=0;i<720;++i){
                const bool warmup=initialRepeat && i<240;
                if(warmup)data[yByte]=uint8_t(i/initialRepeat);
                int phase=(i-(initialRepeat?240:0))%120;
                data[cByte]=uint8_t(warmup?100+i%2:101+(phase<=60?phase:120-phase));
                if(i>=480){data[yByte]=uint8_t((i-480)/2);data[cByte]=uint8_t(100+i%2);}
                Require(observeYuv(),"chroma ramp capture");
                const auto p=c.Observe(same,tick(i),i+1);
                if(!warmup && i<480){
                    Require(p.slot!=Slot::Start,"never generate from accumulated one-code chroma drift");
                    if(i>=(initialRepeat?252:12))
                        Require(p.slot!=Slot::Hold && p.SourceFps()!=30 && p.SourceFps()!=60,
                            "ambiguous 120 Hz input must not retain a slower cadence");
                }
                if(i>=600)Require(p.SourceFps()==60,
                    "independent visible 60 Hz boundaries reacquire after a sparse fade");
            }
        }
        exact.Reset();Require(observeYuv()&&!same,"start a distinct endpoint");
        ++data[cByte];Require(observeYuv()&&same,"single chroma step tolerated");
        ++data[cByte];Require(observeYuv()&&same,"weak steps alone must not manufacture frame boundaries");
        data[cByte]+=2;Require(observeYuv()&&!same,"a two-code step between adjacent captures is visible");
        ++data[yByte];Require(observeYuv()&&!same,"single-pixel single-step luma change is visible");
        ++data[cByte];++data[cByte+cStep];
        Require(observeYuv()&&!same,"a thin chroma-only edge is not noise");
        --data[cByte];++data[cByte+10*cStep];
        Require(observeYuv()&&!same,"a faint chroma-only dot moving far is not noise");
        for(int j=0;j<9;++j)++data[cByte+(j/6)*pitch+(j%6)*2*cStep];
        Require(observeYuv()&&!same,"widespread one-code differences are not noise");
    }
}

void TestNv12Cadence(int64_t period, int expectedRate) {
    constexpr int w = 64, h = 16;
    constexpr size_t stride = 80;
    std::vector<uint8_t> frame(stride * h * 3 / 2, 80);
    ContentFrameRateMonitor monitor;
    int rate = -1;
    for (int i = 0; i <= 64; ++i) {
        // A small chroma-only region at the end of the last row changes at
        // 30 fps; capture noise and row padding change on every sample.
        std::fill(frame.begin(), frame.end(), uint8_t(80 + (i % 2) * 2));
        frame[stride * (h * 3 / 2 - 1) + w - 1] = uint8_t(80 + ((i / 2) % 2) * 20);
        for (size_t row = 0; row < h * 3 / 2; ++row)
            frame[row * stride + w] = (i % 2) ? 0 : 255;
        rate = monitor.Observe(frame.data(), frame.size(), stride, w, h, VideoPixelFormat::Nv12,
                               1 + i * period, uint64_t(i + 1));
    }
    Require(rate == expectedRate, "noise-tolerant 2:2 cadence includes chroma and ignores padding");
    for (int i = 0; i <= 129; ++i) {
        frame[0] = (i % 2) ? 80 : 180;
        rate = monitor.Observe(frame.data(), frame.size(), stride, w, h, VideoPixelFormat::Nv12,
                               1 + (65 + i) * period, uint64_t(66 + i));
    }
    Require(rate == (period == 16683 ? 599 : 600), "a one-pixel 60 fps change must survive");
    const auto latestArrival = 1 + 194 * period;
    Require(monitor.Observe(frame.data(), frame.size(), stride, w, h, VideoPixelFormat::Nv12,
                            latestArrival + period * 2, 197) == -1,
            "a skipped accepted sample discards the rate window");
    Require(monitor.Observe(frame.data(), frame.size() - 1, stride, w, h, VideoPixelFormat::Nv12,
                            latestArrival + period * 3, 198) == -1, "short plane is never compared");
    monitor.Reset();
    Require(monitor.Observe(frame.data(), frame.size(), stride, w, h, VideoPixelFormat::Nv12,
                            latestArrival + period * 4, 199) == -1, "reset requires a new full window");
}

void TestStationaryInput() {
    std::vector<uint8_t> frame(64 * 8 * 3 / 2, 80);
    ContentFrameRateMonitor monitor;
    int rate = -1;
    for (int i = 0; i <= 30; ++i)
        rate = monitor.Observe(frame.data(), frame.size(), 64, 64, 8, VideoPixelFormat::Nv12,
                               1 + i * 33334, uint64_t(i + 1));
    Require(rate == 0, "stationary picture has zero detected changes, not an assumed 30 fps");
    Require(monitor.Observe(frame.data(), frame.size(), 64, 64, 8, VideoPixelFormat::Nv12,
                            2'000'000, 32) == -1, "a long signal gap expires the last rate");
}

void TestPackedLayouts(VideoPixelFormat format) {
    // Tail widths exercise both the vector and scalar comparison.
    constexpr int w = 18, h = 4;
    const bool p010 = format == VideoPixelFormat::P010;
    const bool bgrx = format == VideoPixelFormat::Rgb32;
    const size_t bpp = bgrx ? 4 : format == VideoPixelFormat::Rgb24 ? 3 : 2;
    const size_t stride = w * bpp + 4;
    const size_t rows = p010 ? h * 3 / 2 : h;
    std::vector<uint8_t> frame(stride * rows, 0);
    const size_t last = (rows - 1) * stride + (w - 1) * bpp;
    ContentFrameRateMonitor monitor;
    int rate = -1;
    for (int i = 0; i <= 60; ++i) {
        frame[stride - 1] = uint8_t(i);
        if (bgrx) {
            frame[3] = uint8_t(i);
            frame[last + 3] = uint8_t(i);
        }
        if (p010) {
            frame[0] = uint8_t(i);
            frame[last] = uint8_t(i);
        }
        rate = monitor.Observe(frame.data(), frame.size(), stride, w, h, format,
                               1 + 16667 * i, uint64_t(i + 1));
    }
    Require(rate == 0, "ignore padding, P010 low bits, and BGRX unused bytes");
    for (int i = 61; i <= 120; ++i) {
        frame[last + (p010 ? 1 : 0)] = (i % 2) ? 32 : 0;
        rate = monitor.Observe(frame.data(), frame.size(), stride, w, h, format,
                               1 + 16667 * i, uint64_t(i + 1));
    }
    Require(rate == 600, "visible packed-format changes are measured at the real cadence");
}

void TestCumulativeChange() {
    std::vector<uint8_t> frame(16 * 8 * 3 / 2, 80);
    ContentFrameRateMonitor monitor;
    int rate = -1;
    for (int i = 0; i <= 60; ++i) {
        frame[15] = uint8_t(80 + i);
        rate = monitor.Observe(frame.data(), frame.size(), 16, 16, 8, VideoPixelFormat::Nv12,
                               1 + 16667 * i, uint64_t(i + 1));
    }
    Require(rate == 150, "small deltas accumulate against the last accepted picture");
}

void TestSparseFrame() {
    constexpr size_t w = 128, h = 2160, pitch = w + 8;
    std::vector<uint8_t> frame(pitch * (h + h / 2), 80);
    ContentFrameRateMonitor monitor;
    int rate = -1;
    for (int i = 0; i <= 120; ++i) {
        // Changes between the fixed sample rows should not turn a held
        // picture into a 60 Hz signal. The final UV row must be sampled.
        frame[pitch] = uint8_t((i % 2) * 24);
        frame[pitch * (h + h / 2 - 1) + w - 1] = uint8_t(((i / 2) % 2) * 24);
        rate = monitor.Observe(frame.data(), frame.size(), pitch, int(w), int(h),
            VideoPixelFormat::Nv12, int64_t(i) * 16667 + 1, uint64_t(i + 1));
    }
    Require(rate == 300, "large padded input samples stable rows from both planes");
}

void ReplayLuma(const char* path, int width, int height, int fps, int repeats) {
    Require(width > 0 && width <= 4096 && height > 0 && height <= 2160 &&
            !(width & 1) && !(height & 1) && fps > 0 && fps <= 240 &&
            repeats > 0 && repeats <= 4, "bad luma replay arguments");
    std::ifstream input(path, std::ios::binary);
    Require(bool(input), "cannot open saved luma sequence");
    const size_t luma = size_t(width) * height;
    std::vector<uint8_t> frame(luma * 3 / 2, 128);
    ContentFrameRateMonitor monitor;
    uint64_t sequence = 0;
    std::vector<double> timings;
    int previous = -1;
    while (input.read(reinterpret_cast<char*>(frame.data()), static_cast<std::streamsize>(luma))) {
        for (int copy = 0; copy < repeats; ++copy) {
            const auto arrival = int64_t(sequence) * 1'000'000 / (fps * repeats) + 1;
            const auto start = std::chrono::steady_clock::now();
            const int rate = monitor.Observe(frame.data(), frame.size(), width, width, height,
                                             VideoPixelFormat::Nv12, arrival, ++sequence);
            timings.push_back(std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - start).count());
            if (rate != previous && rate >= 0) {
                std::printf("at %.2f s, delivered %d fps, detected changes %.1f fps\n",
                            arrival / 1'000'000.0, fps * repeats, rate / 10.0);
                previous = rate;
            }
        }
    }
    Require(!timings.empty() && input.eof() && input.gcount() == 0, "empty or truncated luma trace");
    std::sort(timings.begin(), timings.end());
    std::printf("observations=%zu comparison/copy p95=%.3f ms\n",
                timings.size(), timings[(timings.size() - 1) * 95 / 100]);
}

void CheckHdrPairing(int w,int h,bool bench) {
    using namespace llcv::video;
    const size_t pitch=2*w+(bench?0:12), rows=h*3/2;
    std::vector<uint8_t> image(pitch*rows);
    Vfg120FrameMatch match;
    bool same=false;
    auto check=[&](bool expected){
        Require(match.Observe(image.data(),image.size(),pitch,2*w,rows,same,
            Vfg120FrameMatch::Layout::P010)&&same==expected,"P010 significant bits");
    };
    check(false);
    image[0]=image[2*w-2]=image[h*pitch]=63;
    if(!bench)image[pitch-1]=255;
    check(true);
    image[2*w-2]^=64;
    check(false);
    image[h*pitch]^=64;
    check(true);
    image[h*pitch+1]=1;
    check(false);
    image[h*pitch+4]=image[h*pitch+8]=64;
    check(false);
    Require(!match.Observe(image.data(),image.size()-1,pitch,2*w,rows,same,
        Vfg120FrameMatch::Layout::P010),"truncated P010");
    for(int rate:{60,120})for(int repeat:{1,2,3,4}){
        if((rate==60&&repeat>2)||(bench&&rate!=60))continue;
        InterpolationPresenter p;
        std::vector<double> compare,copy;
        for(int i=0;i<360;++i){
            image[0]=uint8_t(i%64);
            image[(h/2)*pitch+w+1]=uint8_t(i/repeat);
            FrameReferenceCopy pending;
            const auto start=std::chrono::steady_clock::now();
            Require(p.Observe(true,true,1,1,image.data(),image.size(),pitch,w,h,VideoPixelFormat::P010,
                rate,1'000'000+int64_t(i)*1'000'000/rate,i+1,same,&pending),"P010 presenter");
            const auto split=std::chrono::steady_clock::now();
            pending.Commit();
            const auto end=std::chrono::steady_clock::now();
            Require(same==(i%repeat!=0),"P010 duplicate decision");
            if(i>=60){
                Require(p.plan.SourceFps()==(repeat==3?0:rate/repeat),"P010 content rate");
                compare.push_back(std::chrono::duration<double,std::milli>(split-start).count());
                copy.push_back(std::chrono::duration<double,std::milli>(end-split).count());
            }
        }
        if(bench){
            std::sort(compare.begin(),compare.end());
            std::sort(copy.begin(),copy.end());
            std::printf("P010 %dx%d %dfps match p50/p95 %.3f/%.3f ms deferred copy p95 %.3f ms\n",
                w,h,rate/repeat,compare[149],compare[284],copy[284]);
        }
    }
}

void Benchmark(int width, int height, bool rgb) {
    Require(width > 0 && width <= 4096 && height > 0 && height <= 2160 &&
            !(width & 1) && !(height & 1), "bad benchmark dimensions");
    const size_t size = size_t(width) * height * 3 / (rgb ? 1 : 2);
    // Exact duplicate RGB pairs; noisy pairs exercise the NV12 tolerance.
    std::vector<uint8_t> frames[] = {
        std::vector<uint8_t>(size, 80), std::vector<uint8_t>(size, rgb ? 80 : 81),
        std::vector<uint8_t>(size, 120), std::vector<uint8_t>(size, rgb ? 120 : 121)
    };
    ContentFrameRateMonitor monitor;
    std::vector<double> timings;
    int rate = -1;
    for (uint64_t i = 0; i <= 360; ++i) {
        const auto& data = frames[i % 4];
        const auto start = std::chrono::steady_clock::now();
        rate = monitor.Observe(data.data(), size, rgb ? width * 3 : width, width, height,
                               rgb ? VideoPixelFormat::Rgb24 : VideoPixelFormat::Nv12, int64_t(i * 16667 + 1), i + 1);
        const auto elapsed = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
        if (i > 60) timings.push_back(elapsed);
    }
    Require(rate == 300, "benchmark must classify the intended duplicate cadence");
    std::sort(timings.begin(), timings.end());
    std::printf("%dx%d %s: %zu samples, 2:2 input, p95 %.3f ms\n",
                width, height, rgb ? "RGB24" : "NV12", timings.size(), timings[(timings.size() - 1) * 95 / 100]);
}
void CheckFhdDetection() {
    using namespace llcv::video;
    using Layout=Vfg120FrameMatch::Layout;
    constexpr int w=1920,h=1080;
    for (auto layout:{Layout::Nv12,Layout::Yuy2,Layout::Uyvy}) {
        const bool planar=layout==Layout::Nv12;
        const int row=planar?w:2*w, rows=planar?h+h/2:h;
        const int uv=planar?h*row:layout==Layout::Yuy2?1:0;
        std::vector<uint8_t> img(size_t(row)*rows,128);
        const size_t luma=(h-1)*row+(layout==Layout::Uyvy?1:0);
        Vfg120FrameMatch match; Vfg120Cadence cadence;
        std::vector<double> ms; int generated=0;
        for(int i=0;i<480;++i) {
            img[luma]=static_cast<uint8_t>(i/2);
            img[uv]=uint8_t(100+i%2);
            const auto start=std::chrono::steady_clock::now();
            bool same=false;
            Require(match.Observe(img.data(),img.size(),row,row,rows,same,layout),"FHD input accepted");
            auto p=cadence.Observe(same,1'000'000LL+i*1'000'000LL/120,i+1);
            if(i>=120){
                ms.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
                Require(p.SourceFps()==60,"FHD noisy repeats still locked to 60 fps");
                generated+=p.slot==Vfg120Cadence::Slot::Start;
            }
        }
        Require(generated==180,"FHD 2:2 noisy input: one midpoint request per pair");
        std::sort(ms.begin(),ms.end());
        std::printf("FHD %s: 360 samples, %d midpoint requests, CPU detection p95 %.3f ms\n",
            planar?"NV12":layout==Layout::Yuy2?"YUY2":"UYVY",generated,ms[341]);
    }
}

void CheckHighResolutionDetection(int w, int h) {
    using namespace llcv::video;
    using Layout=Vfg120FrameMatch::Layout;
    using Slot=Vfg120Cadence::Slot;
    static_assert(SupportsVfg120Size(1920,1080) && SupportsVfg120Size(2560,1440) &&
                  SupportsVfg120Size(3840,2160) && !SupportsVfg120Size(4096,2160) &&
                  !SupportsVfg120Size(2560,1080));
    for(auto layout:{Layout::Rgb,Layout::Bgrx,Layout::Nv12,Layout::Yuy2,Layout::Uyvy}) {
        const bool planar=layout==Layout::Nv12;
        const int bpp=planar?1:layout==Layout::Rgb?3:layout==Layout::Bgrx?4:2;
        const int row=w*bpp,pitch=row+16,rows=planar?h+h/2:h;
        std::vector<uint8_t> image(size_t(pitch)*rows,128);
        const size_t last=size_t(h-1)*pitch+(w-1)*bpp+(layout==Layout::Uyvy);
        for(int repeat:{1,2,3,4}) {
            Vfg120FrameMatch match; Vfg120Cadence cadence;
            int starts=0;
            for(int i=0;i<180;++i) {
                image[last]=uint8_t(i/repeat);
                image[row]=uint8_t(i); // padding only
                if(layout==Layout::Bgrx)image[3]=uint8_t(i);
                bool same=false;
                Require(match.Observe(image.data(),image.size(),pitch,row,rows,same,layout),"capture layout");
                auto plan=cadence.Observe(same,1'000'000LL+i*1'000'000LL/120,i+1);
                if(i>=60) {
                    Require(plan.SourceFps()==(repeat==3?0:120/repeat),"detect the actual content rate");
                    if(repeat==1||repeat==3) Require(plan.slot==Slot::Native||plan.slot==Slot::Unlocked,
                                                     "40/120 fps must not hold or interpolate");
                    starts+=plan.slot==Slot::Start;
                }
            }
            Require(starts==((repeat==2||repeat==4)?120/repeat:0),"midpoint count");
        }
    }
    std::printf("%dx%d: all five SDR layouts passed 30/40/60/120 fps\n",w,h);
}

void Check60HzDetection() {
    using namespace llcv::video;
    using Slot=Vfg120Cadence::Slot;
    using Admission=Vfg120Admission;
    static_assert(UseAutoContentPairing(60,60) && UseAutoContentPairing(60,59) &&
                  !UseAutoContentPairing(0,60) && !UseAutoContentPairing(120,120) &&
                  !UseAutoContentPairing(60,120) && !UseAutoContentPairing(60,30));
    static_assert(VfgAutoCaptureRate(59)==60 && VfgAutoCaptureRate(50)==0);
    static_assert(VfgAutoMidpointSlotUs(60,30)==16666 && VfgAutoMidpointSlotUs(60,60)==8333 &&
                  VfgAutoMidpointSlotUs(120,30)==8333);
    constexpr auto tick=[](int n){return 1'000'000LL+n*1'000'000LL/60;};
    Require(AdmitVfg120Midpoint(tick(0),tick(0)+12000,true,VfgAutoMidpointSlotUs(60,30))==Admission::Midpoint &&
            AdmitVfg120Midpoint(tick(0),tick(0)+16666,true,VfgAutoMidpointSlotUs(60,30))==Admission::Expired &&
            AdmitVfg120Midpoint(tick(0),tick(0)+12000,true,VfgAutoMidpointSlotUs(60,60))==Admission::Expired &&
            AdmitVfg120Midpoint(tick(0),tick(0)+3000,false,VfgAutoMidpointSlotUs(60,30))==Admission::Cancelled,
            "60 Hz admission distinguishes the detected 30 and 60 fps budgets");
    for(int fps:{59,60}) {
        Vfg120Cadence cadence;
        Vfg120ImmediatePacing pacing;
        for(int i=0;i<100;++i){
            auto p=cadence.Observe(i%2==1,tick(i),i+1,fps);
            Require(p.slot!=Slot::Hold,"60 Hz auto detection never skips a capture slot");
            if(i>=28) {
                Require(p.SourceFps()==30 && p.slot==(i%2?Slot::Original:Slot::Start),
                    "60 Hz double repeats form one midpoint and one original");
                if(i%2==0) pacing.Generated(tick(i),tick(i)+12000,30,fps);
                else Require(p.pairedOriginal && pacing.Take(p,tick(i))==tick(i-1)+28666,
                    "preserve generated-to-original spacing after a slow 30 fps midpoint");
            }
        }
        auto gap=cadence.Observe(false,tick(101),102,fps);
        Require(gap.slot==Slot::Original && !gap.pairedOriginal && !pacing.Take(gap,tick(101)),
            "a dropped 60 Hz packet does not extend a pair or a scheduled wait");
        for(int i=102;i<170;++i){
            auto p=cadence.Observe(false,tick(i),i+1,fps);
            if(i>=130) Require(p.slot==Slot::Native && p.SourceFps()==60,"stable native 60 uses the 2x path");
        }
        for(int i=170;i<205;++i) {
            auto p=cadence.Observe(true,tick(i),i+1,fps);
            Require(p.slot!=Slot::Start&&p.slot!=Slot::Native,"stationary 60 Hz input avoids generation");
        }
        cadence.Reset();
        for(int i=0;i<80;++i){
            auto p=cadence.Observe(i%3!=0,tick(i),i+1,fps);
            Require(!p.SourceFps()&&p.slot!=Slot::Start,"unsupported rate at 60 Hz passes through");
        }
    }
}
void CheckOriginalRepeats() {
    using F=VideoPixelFormat;
    for(auto f:{F::Nv12,F::Yuy2,F::Uyvy,F::Rgb24,F::Rgb32}) {
        llcv::video::OriginalRepeats repeats;
        constexpr unsigned pitch=72;
        std::array<uint8_t,pitch*12> image{};
        const unsigned width=f==F::Nv12?16:f==F::Rgb24?48:f==F::Rgb32?64:32;
        const unsigned rows=f==F::Nv12?12:8;
        auto next=[&](int n) {
            llcv::video::FrameReferenceCopy copy;
            bool skip=repeats.Observe(image.data(),image.size(),pitch,16,8,f,n,n*16667LL,copy);
            copy.Commit();
            if(!skip) repeats.Presented(n*16667LL);
            return skip;
        };
        Require(!next(1) && next(2),"only a confirmed repeat may be omitted");
        ++image[width]; // row padding
        if(f==F::Rgb32) ++image[3];
        Require(next(3),"ignore padding and X, not visible bytes");
        ++image[(rows-1)*pitch+width-(f==F::Rgb32?2:1)];
        Require(!next(4) && next(5),"single visible code change, including NV12 chroma");
        Require(!next(7),"missed capture must refresh");
        for(int i=8;i<22;++i) Require(next(i),"static frame held");
        Require(!next(22),"refresh during prolonged still");
        repeats.Reset();
        Require(!next(23),"no stale reference across a mode change");
        for(int i=24;i<624;++i) {
            const bool fresh=i<224 || i>=424 || !(i%2);
            if(fresh) ++image[0];
            Require(next(i)!=fresh,"no rate lock or delayed submission at a 60/30 boundary");
        }
    }
}

void CheckStillResume() {
    using llcv::video::Vfg120Cadence;
    using Slot=Vfg120Cadence::Slot;
    for(int before:{30,60}) for(int after:{30,60}) for(int hold:{13,180,3600}) {
        Vfg120Cadence cadence;
        int i=0;
        auto next=[&](bool same){
            ++i;
            return cadence.Observe(same,1'000'000+i*1'000'000LL/60,i,60);
        };
        for(int j=0;j<90;++j) next(j%(60/before)!=0);
        for(int j=0;j<hold;++j){
            const auto p=next(true);
            Require(p.slot!=Slot::Native && p.slot!=Slot::Start,"no generation while still");
            if(j>=11) Require(p.slot==Slot::Still&&!p.SourceFps()&&!p.pairedOriginal,
                "paused playback must not claim the old rate or schedule a wait");
        }
        const int repeat=60/after, seed=(before==after?1:10)*repeat;
        for(int j=0;j<72;++j){
            const auto p=next(j%repeat!=0);
            if(j<seed) Require(!p.SourceFps(),"no speculative rate while checking the new cadence");
            else if(j==seed) Require(p.InputFps()==after &&
                (before==after ? p.slot==Slot::Prime && !p.SourceFps() : p.slot==Slot::Seed && p.SourceFps()==after),
                "only matching rates prepare early and only as an unconfirmed endpoint");
            else if(j<seed+repeat) Require(p.slot==Slot::Original && !p.pairedOriginal &&
                p.SourceFps()==(before==after?0:after),"hold no slot for an ungenerated midpoint");
            else Require(p.SourceFps()==after && p.slot==(repeat==1?Slot::Native:
                         j%repeat ? Slot::Original : Slot::Start),"uninterrupted resumed cadence");
        }
        if(hold==180) std::printf("%d -> still -> %d: first generation request %.1f ms\n",
            before,after,(seed+repeat)*1000./60);
    }
    // At 59.94 Hz, a brief animation can look like the old cadence and
    // disappear, change rate or lose a capture just after the seed.
    for(int repeat:{1,2}) for(int skip:{0,1,30}){
        Vfg120Cadence cadence;
        int i=0;
        const auto next=[&](bool same){
            ++i;
            return cadence.Observe(same,1'000'000+i*1'001'000LL/60,i,59);
        };
        for(int j=0;j<90;++j) next(j%repeat!=0);
        for(int j=0;j<60;++j) next(true);
        for(int j=0;j<=repeat;++j){
            const auto p=next(j%repeat!=0);
            Require(!p.SourceFps() && p.slot==(j==repeat?Slot::Prime:Slot::Unlocked),
                "a short animation can seed but never generate from the paused image");
        }
        i+=skip;
        if(!skip && repeat==1) next(true); // 60 -> 30; 30 -> 60 changes on the next capture
        const int resumed=skip ? repeat : 3-repeat;
        for(int j=0;j<8*resumed;++j){
            const auto p=next(j%resumed!=0);
            Require(!p.SourceFps() && !p.pairedOriginal,
                "a contradictory interval, dropped capture or signal gap cancels fast resume");
        }
    }
    // Enumerate every change/repeat pattern before the ordinary ten-vote
    // detector can lock. Only a continuous prefix of the old rate may pair.
    for(int repeat:{1,2}){
        Vfg120Cadence paused;
        auto tick=[](int i){return 1'000'000+i*1'000'000LL/60;};
        for(int i=0;i<180;++i) paused.Observe(i>=60 || i%repeat!=0,tick(i),i+1,60);
        for(unsigned mask=0;mask<1024;++mask){
            auto c=paused;
            bool matches=true;
            int first=-1;
            for(int j=0;j<10;++j){
                const bool changed=(mask & (1u<<j))!=0;
                const auto p=c.Observe(!changed,tick(180+j),181+j,60);
                // Leading repeats just extend the pause.
                if(first<0 && changed) first=j;
                if(first<0) continue;
                const int elapsed=j-first;
                matches &= changed==(elapsed%repeat==0);
                const bool generate=p.slot==Slot::Start || p.slot==Slot::Native;
                Require(generate==(matches && changed && elapsed>=2*repeat),
                    "irregular resume never generates before two complete matching intervals");
                if(elapsed<2*repeat) Require(!p.SourceFps() && !p.pairedOriginal,
                    "no speculative FPS display or original-frame timer");
            }
        }
    }
    Vfg120Cadence cold;
    for(int j=0;j<68;++j){
        const auto p=cold.Observe(j>0 && j<60,1'000'000+j*16'667LL,j+1,60);
        Require(!p.SourceFps(),"a stationary startup has no previous rate to resume");
    }
}

void CheckHdmiReconnectionPolicy() {
    using Probe=llcv::video::HdmiAutoCaptureProbe;
    const auto replay=[](Probe& probe, int repeats, int64_t start, uint64_t firstSequence=1) {
        for(int i=0;i<410;++i) {
            const int64_t t=start+i*1'000'000LL/120;
            probe.OnFrame(t,0);
            probe.OnPicture(t,firstSequence+i,repeats ? i%repeats!=0 : i>0,i>0 || firstSequence>1);
        }
        return probe.RequestedRate();
    };
    for(const auto [repeats,detected] : {std::pair{0,0},std::pair{1,120},std::pair{2,60},
                                       std::pair{3,0},std::pair{4,30}}) {
        Probe probe(120);
        Require(replay(probe,repeats,1'000'000)==(detected==60 || detected==30 ? 60 : 0) &&
            probe.DetectedRate()==detected,"only stable 30 or 60 fps content asks for 60 Hz capture");
    }
    for (int notification : {0,1}) {
        Probe returning(120);
        returning.OnFrame(1'000'000,0);
        returning.AnnounceRate(60);
        returning.OnFrame(2'000'000,2'000'000);
        Require(returning.ConnectedRateChanged(),"recording defers a 60 Hz announcement");
        if (!notification) returning.AnnounceRate(120);
        returning.OnFrame(3'000'000,3'000'000);
        if (notification) returning.AnnounceRate(120);
        Require(replay(returning,2,3'008'333)==60 && returning.DetectedRate()==60,
                "return to 120 resumes probing whether the new type accompanies or follows the first frame");
    }
    Probe deferred(120);
    const auto at=[](int i) { return 1'000'000+i*1'000'000LL/120; };
    Require(replay(deferred,2,at(0))==60 && deferred.WantsPicture(at(410)),
        "the recorder can defer a downgrade without stopping observation");
    Require(replay(deferred,2,at(410),411)==60,
        "continuing the same cadence keeps the deferred request eligible");
    for (int i=820;i<824;++i) {
        deferred.OnFrame(at(i),0);
        deferred.OnPicture(at(i),i+1,false,true);
        if (i==821) Require(!deferred.RequestedRate(),
            "the first contradictory complete group revokes the deferred downgrade");
    }
    Require(replay(deferred,1,at(824),825)==0 && deferred.DetectedRate()==120,
        "a native 120 fps stream cannot inherit a deferred downgrade without an HDMI gap");
    Probe interrupted(120);
    Require(replay(interrupted,2,1'000'000)==60,"lower cadence has a pending downgrade");
    interrupted.OnFrame(5'500'000,5'500'000);
    Require(!interrupted.RequestedRate() && !interrupted.WantsPicture(5'600'000) &&
        replay(interrupted,1,5'750'000)==0 && interrupted.DetectedRate()==120,
        "a new gap cancels the deferred downgrade before the new input is classified");
    Probe afterRejectedDowngrade(120,60);
    Require(replay(afterRejectedDowngrade,2,1'000'000)==0,"a rejected mode is not retried without a new gap");
    afterRejectedDowngrade.OnFrame(5'500'000,5'500'000);
    Require(!afterRejectedDowngrade.WantsPicture(5'600'000) &&
        replay(afterRejectedDowngrade,2,5'750'000)==60,"120 Hz rechecks lower cadence after a settled gap");

    Probe reopened(60,0,true);
    reopened.OnFrame(at(0),0);
    reopened.OnFrame(at(0)+Probe::kResumeSettleUs-1,0);
    Require(!reopened.RequestedRate(),"first packet of a rebuilt graph must not trigger an immediate switch");
    reopened.OnFrame(at(0)+Probe::kResumeSettleUs,0);
    Require(reopened.RequestedRate()==120,"a rebuilt 60 Hz graph preserves the previous signal loss");
    Probe again(60,0,true);
    again.OnFrame(at(0),0);
    again.OnFrame(at(60),at(60));
    Require(!again.RequestedRate(),"an isolated resumed packet cannot satisfy the settling window");
    again.OnFrame(at(60)+Probe::kResumeSettleUs,at(60));
    Require(again.RequestedRate()==120,"wait for a stable return after a second interruption");
    Probe high(120,60,true);
    Require(replay(high,1,at(0))==0 && high.DetectedRate()==120,
        "native 120 stays original after a rebuild");
    Probe low(120,60,true);
    Require(replay(low,4,at(0))==60 && low.DetectedRate()==30,
        "a fresh signal permits a new 30 fps lock after an earlier rejected downgrade");
    Probe lower(60);
    lower.OnFrame(1'000'000,0);
    lower.OnFrame(1'800'000,1'800'000);
    lower.OnFrame(2'100'000,1'800'000);
    Require(!lower.RequestedRate(),"startup or reconnect grace ignores early gaps");
    lower.OnFrame(3'000'000,3'000'000);
    lower.OnFrame(3'200'000,3'000'000);
    Require(!lower.RequestedRate(),"60 Hz waits until the resumed input settles");
    lower.OnFrame(3'220'000,3'000'000);
    lower.OnFrame(4'000'000,3'000'000);
    Require(lower.RequestedRate()==120,"the owner can reopen at 120 after recording finalizes");
    lower.OnFrame(4'500'000,4'500'000);
    Require(!lower.RequestedRate(),"a second signal interruption restarts the settling window");

    for (int connected : {60,120}) {
        const int rejected=180-connected;
        Probe restored(connected,rejected);
        Require(restored.AnnounceRate(rejected) && restored.ConnectedRateChanged(),
            "the rejected rate remains a valid layout-compatible media announcement");
        restored.OnFrame(at(0),0);
        Require(!restored.RequestedRate(),"replaying the rejected announcement cannot reopen the graph");
        Require(restored.AnnounceRate(connected),"the device may first announce a brief startup return");
        restored.OnFrame(at(2),0);
        Require(restored.AnnounceRate(rejected),"the rejected startup announcement may be repeated");
        restored.OnFrame(at(130),0);
        Require(!restored.RequestedRate(),"a brief return during startup does not unblock the failed mode");
        restored.OnFrame(at(240),at(240));
        Require(!restored.RequestedRate(),"a new HDMI gap still waits for the signal to settle");
        restored.OnFrame(at(240)+Probe::kResumeSettleUs,at(240));
        Require(restored.RequestedRate()==rejected,"the failed mode can be retried after a genuine new gap");

        Probe explicitReturn(connected,rejected);
        explicitReturn.AnnounceRate(rejected);
        explicitReturn.OnFrame(at(0),0);
        explicitReturn.AnnounceRate(connected);
        explicitReturn.OnFrame(at(120),0);
        explicitReturn.OnFrame(at(150),0);
        explicitReturn.AnnounceRate(rejected);
        explicitReturn.OnFrame(at(151),0);
        Require(explicitReturn.RequestedRate()==rejected,
            "a settled driver-announced return also permits a later mode change without a gap");
    }
    std::puts("HDMI auto: 120 Hz original, 30/60 Hz reconnection and deferred decisions passed");
}
} // namespace

int main(int argc, char** argv) {
    {
        llcv::capture::AdaptiveCaptureSession session;
        Require(session.Rate()==120 && session.Advance(false,0,true) &&
                session.Rate()==60 && session.RejectedRate()==120,
                "60-only device gets a single fallback");
        Require(!session.Advance(false,0,true), "no repeated failed graph opens");
        Require(session.Advance(true,120,false) && session.RejectedRate()==0 &&
                session.Advance(true,60,false) && session.Advance(false,0,true) &&
                session.Rate()==120 && session.RejectedRate()==60,
                "after a signal change fall back to the last running graph");
        Require(!session.Advance(false,0,false), "unrelated failures do not retry");
    }
    if (argc==2 && std::string_view(argv[1])=="--check-hdmi-auto") { CheckHdmiReconnectionPolicy(); return 0; }
    if (argc==2 && std::string_view(argv[1])=="--check-startup") { CheckAutoStartup(false); return 0; }
    if (argc==2 && std::string_view(argv[1])=="--check-fhd-detection") { CheckFhdDetection(); return 0; }
    if(argc==2 && std::string_view(argv[1])=="--bench-p010"){
        for(int w:{1920,2560,3840})CheckHdrPairing(w,w*9/16,true);
        return 0;
    }
    if (argc == 7 && std::string_view(argv[1]) == "--replay-luma") {
        ReplayLuma(argv[2], std::atoi(argv[3]), std::atoi(argv[4]),
                   std::atoi(argv[5]), std::atoi(argv[6]));
        return 0;
    }
    if (argc == 4 && (std::string_view(argv[1]) == "--bench-rgb24" || std::string_view(argv[1]) == "--bench-nv12")) {
        Benchmark(std::atoi(argv[2]), std::atoi(argv[3]), std::string_view(argv[1]) == "--bench-rgb24");
        return 0;
    }
    Require(argc == 1, "expected no arguments, --bench-rgb24/--bench-nv12 width height, or --replay-luma path width height fps repeats");
    CheckHdrPairing(66,38,false);
    TestNv12Cadence(16667, 300);
    TestNv12Cadence(16683, 300);
    TestStationaryInput();
    TestSparseFrame();
    for (const auto format : {VideoPixelFormat::P010, VideoPixelFormat::Yuy2, VideoPixelFormat::Uyvy,
                              VideoPixelFormat::Rgb24, VideoPixelFormat::Rgb32})
        TestPackedLayouts(format);
    TestCumulativeChange();
    CheckAutoStartup(true);
    CheckHighResolutionDetection(2560,1440);
    CheckHighResolutionDetection(3840,2160);
    Check60HzDetection();
    CheckOriginalRepeats();
    CheckStillResume();
    CheckHdmiReconnectionPolicy();
    TestVfgAutoCadence();
    std::puts("ContentFrameRateTests passed");
}
