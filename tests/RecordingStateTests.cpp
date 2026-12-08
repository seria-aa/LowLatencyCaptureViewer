#include "recording/Recorder.h"
#include "recording/RecordingStatusPresentation.h"
#include <mfapi.h>
#include <mferror.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace llcv::recording {
struct RecorderTestAccess {
    static bool HasWorker(const Recorder& subject) { return subject.worker_.joinable(); }
    static uint64_t AudioSamples(const Recorder& subject) { return subject.audioCount_.load(); }
    static uint64_t VideoSamples(const Recorder& subject) { return subject.videoCount_.load(); }
};
}

using llcv::recording::Failure;
using llcv::recording::Options;
using llcv::recording::Phase;
using llcv::recording::RateControl;
using llcv::recording::Recorder;
namespace presentation = llcv::recording::presentation;
using Microsoft::WRL::ComPtr;
namespace {
int failures = 0;
void Expect(bool passed, const char* message) {
    if (!passed) { ++failures; std::printf("FAIL: %s\n", message); }
}
void Check(HRESULT result) { if (FAILED(result)) throw result; }
template<class Predicate>
bool WaitFor(Predicate predicate, unsigned timeoutMs = 15000) {
    const auto begin = GetTickCount64();
    do {
        if (predicate()) return true;
        Sleep(10);
    } while (GetTickCount64() - begin < timeoutMs);
    return predicate();
}
void WaitIdle(Recorder& recorder) {
    if (!WaitFor([&] { return !recorder.Busy(); })) {
        Expect(false, "recording worker reaches a terminal state before deadline");
        throw HRESULT_FROM_WIN32(WAIT_TIMEOUT);
    }
}
bool WaitRecording(Recorder& recorder) {
    const bool ready = WaitFor([&] { return recorder.Recording() || !recorder.Busy(); });
    Expect(ready && recorder.Recording(), "CPU recorder starts without hardware encoder dependencies");
    return ready && recorder.Recording();
}
struct TemporaryFiles {
    std::filesystem::path directory = std::filesystem::temp_directory_path() /
        (L"LLCV-recording-state-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
         std::to_wstring(GetTickCount64()));
    std::vector<std::filesystem::path> files;
    TemporaryFiles() { std::filesystem::create_directory(directory); }
    std::filesystem::path Path(const wchar_t* name) {
        auto path = directory / name;
        files.push_back(path);
        return path;
    }
    ~TemporaryFiles() {
        // Only exact files created by this test, never a recursive directory removal.
        std::error_code error;
        for (const auto& file : files) std::filesystem::remove(file, error);
        std::filesystem::remove(directory, error);
    }
};
void Sentinel(const std::filesystem::path& path) {
    std::ofstream stream(path, std::ios::binary);
    stream << "LLCV-preserve-this-file";
    if (!stream) throw E_FAIL;
}
bool SentinelPreserved(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    const std::string contents((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    return contents == "LLCV-preserve-this-file";
}
ComPtr<IMediaSample> Sample(IMemAllocator* allocator, long bytes, LONGLONG time, LONGLONG duration) {
    ComPtr<IMediaSample> sample;
    Check(allocator->GetBuffer(&sample, nullptr, nullptr, 0));
    Check(sample->SetActualDataLength(bytes));
    LONGLONG end = time + duration;
    Check(sample->SetTime(&time, &end));
    return sample;
}
void Feed(Recorder& recorder, int frames, bool inspectLiveStatus, bool includeAudio = true,bool expectRunning=true,
          LONGLONG offset = 0, int fps = 30, int announcedFps = 0) {
    constexpr long width = 640, height = 360, frameBytes = width * height * 3 / 2;
    ComPtr<IMemAllocator> allocator;
    Check(CoCreateInstance(CLSID_MemoryAllocator, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&allocator)));
    ALLOCATOR_PROPERTIES requested{ 2, frameBytes, 1, 0 }, actual{};
    Check(allocator->SetProperties(&requested, &actual));
    Check(allocator->Commit());
    const auto began = std::chrono::steady_clock::now();
    const int audioFrames = 48000 / fps;
    for (int frame = 0; frame < frames && recorder.Recording(); ++frame) {
        std::this_thread::sleep_until(began + std::chrono::nanoseconds(frame * 1000000000LL / fps));
        const auto time = offset + frame * 10000000LL / fps;
        auto video = Sample(allocator.Get(), frameBytes, time, 10000000 / fps);
        BYTE* pixels = nullptr;
        Check(video->GetPointer(&pixels));
        std::memset(pixels, 128, frameBytes);
        for (long y = 0; y < height; ++y) for (long x = 0; x < width; ++x)
            pixels[y * width + x] = static_cast<BYTE>(16 + ((x + frame * 3) % 220));
        recorder.Push(true, video.Get(), announcedFps);
        if (includeAudio) {
            auto audio = Sample(allocator.Get(), audioFrames * 4, time, 10000000 / fps);
            BYTE* bytes = nullptr;
            Check(audio->GetPointer(&bytes));
            auto* pcm = reinterpret_cast<short*>(bytes);
            for (int i = 0; i < audioFrames; ++i)
                pcm[i * 2] = pcm[i * 2 + 1] = static_cast<short>(6000 * std::sin(i * 6.283185307179586 / 48));
            recorder.Push(false, audio.Get());
        }
        if (inspectLiveStatus && frame == 45) {
            const auto snapshot = recorder.GetSnapshot();
            Expect(snapshot.phase == Phase::Recording && snapshot.busy,
                   "recording state stays distinct from preparing/finalizing");
            Expect(snapshot.elapsedMs >= 1000,
                   "live indicator reports elapsed recording time");
            Expect(!presentation::Build(snapshot, true).canOpenVideo,
                   "unfinalized output cannot be opened from the recording notification");
        }
    }
    if(expectRunning)Expect(recorder.Recording(), "paced CPU clip does not overflow bounded recording queues");
}
void FeedAudioOnly(Recorder& recorder, LONGLONG offset, int count, long packetMs=10) {
    ComPtr<IMemAllocator> allocator;
    Check(CoCreateInstance(CLSID_MemoryAllocator,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&allocator)));
    const long bytes=48*4*packetMs;
    const auto duration=packetMs*10000LL;
    ALLOCATOR_PROPERTIES requested{1,bytes,1,0},actual{};
    Check(allocator->SetProperties(&requested,&actual));
    Check(allocator->Commit());
    for(int i=0;i<count && recorder.Recording();++i){
        auto audio=Sample(allocator.Get(),bytes,offset+i*duration,duration);
        BYTE* pcm=nullptr;Check(audio->GetPointer(&pcm));
        std::memset(pcm,0,bytes);
        recorder.Push(false,audio.Get());
        Sleep(packetMs);
    }
}
}

int main() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(com)) return 1;
    const HRESULT mf = MFStartup(MF_VERSION);
    if (FAILED(mf)) { CoUninitialize(); return 1; }
    try {
        TemporaryFiles temporary;
        Recorder recorder;
        const auto idle = recorder.GetSnapshot();
        Expect(idle.phase == Phase::Idle && !idle.busy && !idle.playable,
               "new recorder is idle with no openable stale file");

        llcv::video::VideoSampleFormat video{};
        video.valid = true; video.width = 640; video.height = 360; video.fps = 30;
        video.stride = 640; video.format = llcv::settings::VideoPixelFormat::Nv12;
        llcv::capture_audio::Format audio{};
        audio.channels = 2; audio.containerBits = audio.validBits = 16; audio.blockAlign = 4;
        audio.path = llcv::capture_audio::Path::Direct16BitStereo;
        Options options; options.encoder = L"cpu"; options.rateControl = RateControl::Bitrate; options.videoMbps = 2;

        const auto invalidFile = temporary.Path(L"invalid-input.mp4");
        auto invalid = video; invalid.format = llcv::settings::VideoPixelFormat::P010;
        recorder.Configure(invalid, audio, {}, false, options);
        Expect(!recorder.Start(invalidFile.wstring()), "unsupported input fails before worker starts");
        auto state = recorder.GetSnapshot();
        Expect(state.phase == Phase::Failed && state.failure == Failure::InvalidInput &&
               state.result==llcv::recording::UnsupportedVideoRecording && !state.busy && !state.playable,
               "invalid input has actionable terminal failure without an openable file");
        Expect(!std::filesystem::exists(invalidFile), "unsupported input does not create a misleading empty video");

        const auto silentFile=temporary.Path(L"video-only.mp4");
        recorder.Configure(video,{},{},false,options);
        Expect(!recorder.Start(silentFile.wstring()),"recording without capture audio rejected before startup");
        state=recorder.GetSnapshot();
        Expect(state.phase==Phase::Failed && state.failure==Failure::InvalidInput &&
            state.result==llcv::recording::NoCaptureAudioRecording && !state.busy && !state.playable &&
            !llcv::recording::RecorderTestAccess::HasWorker(recorder),"video-only rejection has dedicated reason and starts no worker");
        Expect(!std::filesystem::exists(silentFile),"video-only rejection creates no recording file");
        const auto floatAudioFile=temporary.Path(L"float-audio.mp4");
        auto floatAudio=audio;
        floatAudio.encoding=llcv::capture_audio::Encoding::FloatPcm;
        floatAudio.path=llcv::capture_audio::Path::ConvertTo16BitStereo;
        floatAudio.containerBits=floatAudio.validBits=32;floatAudio.blockAlign=8;
        recorder.Configure(video,floatAudio,{},false,options);
        Expect(!recorder.Start(floatAudioFile.wstring()),"unsupported capture audio is rejected before startup");
        state=recorder.GetSnapshot();
        Expect(state.result==llcv::recording::UnsupportedAudioRecording &&
            state.phase==Phase::Failed && state.failure==Failure::InvalidInput && !state.busy &&
            !llcv::recording::RecorderTestAccess::HasWorker(recorder) && !std::filesystem::exists(floatAudioFile),
            "float audio rejection has its own reason and does not create files or start a worker");

        const auto uyvyFile=temporary.Path(L"unsupported-uyvy.mp4");
        auto uyvy=video;uyvy.format=llcv::settings::VideoPixelFormat::Uyvy;uyvy.stride=uyvy.width*2;
        recorder.Configure(uyvy,audio,{},false,options);
        Expect(!recorder.Start(uyvyFile.wstring()),"UYVY/HDYC recording rejected before startup");
        state=recorder.GetSnapshot();
        Expect(state.phase==Phase::Failed && state.failure==Failure::InvalidInput &&
            state.result==llcv::recording::UnsupportedUyvyRecording && !state.busy && !state.playable &&
            !llcv::recording::RecorderTestAccess::HasWorker(recorder),"UYVY rejection has dedicated reason and starts no worker");
        Expect(!std::filesystem::exists(uyvyFile),"UYVY rejection creates no recording file");
        for(bool english:{false,true}) {
            const auto view=presentation::Build(state,english);
            Expect(view.description.find(L"UYVY/HDYC")!=std::wstring::npos &&
                view.description.find(english?L"screenshots":L"스크린샷")!=std::wstring::npos &&
                view.description.find(english?L"not recording":L"스크린샷만 지원")!=std::wstring::npos &&
                view.description.find(L"RGB24")!=std::wstring::npos && view.description.find(L"XRGB")!=std::wstring::npos &&
                !view.canOpenVideo && !view.canOpenFolder,"UYVY rejection clearly explains playback/screenshots only in both languages");
        }
        const auto uyvyExisting=temporary.Path(L"unsupported-uyvy-existing.mp4");Sentinel(uyvyExisting);
        Expect(!recorder.Start(uyvyExisting.wstring()) && SentinelPreserved(uyvyExisting),
            "UYVY rejection never touches an existing target");

        for(auto format:{llcv::settings::VideoPixelFormat::Rgb24,llcv::settings::VideoPixelFormat::Rgb32}) {
            auto rgb=video;rgb.format=format;rgb.stride=1;
            const auto rgbFile=temporary.Path(L"invalid-rgb.mp4");
            recorder.Configure(rgb,audio,{},false,options);
            Expect(!recorder.Start(rgbFile.wstring()),"malformed RGB stride rejected before startup");
            Expect(!std::filesystem::exists(rgbFile) &&
                !llcv::recording::RecorderTestAccess::HasWorker(recorder),"invalid RGB creates no file or worker");
        }

        // Exercise the real pre-file admission path, not just its policy helper.
        // Faster hosts may legitimately admit it; never hard-code a CPU speed.
        {
            auto rgb = video; rgb.format = llcv::settings::VideoPixelFormat::Rgb32;
            rgb.width = 3840; rgb.height = 2160; rgb.stride = 3840 * 4; rgb.fps = 60;
            auto native = options; native.maxHeight = 0; native.maxFps = 60;
            const auto file = temporary.Path(L"rgb-native-admission.mp4");
            recorder.Configure(rgb, audio, {}, false, native);
            Expect(recorder.Start(file.wstring()), "valid RGB admission runs asynchronously");
            Expect(WaitFor([&] { return recorder.Recording() || !recorder.Busy(); }),
                "RGB preflight resolves without blocking indefinitely");
            state = recorder.GetSnapshot();
            Expect(state.rgbConversionMs > 0 && std::abs(state.rgbBudgetMs - 1000.0 / 60) < 1e-6 &&
                state.rgbBufferBytes == uint64_t(3840) * 2160 * (4 * 4 + 3 * 16 / 2),
                "worker publishes selected FPS budget and bounded real 4K frame pools");
            std::printf("RGB native admission: recording=%u result=%08X convert=%.3f ms budget=%.3f ms pools=%.2f MiB file=%u\n",
                recorder.Recording() ? 1u : 0u, unsigned(state.result), state.rgbConversionMs,
                state.rgbBudgetMs, state.rgbBufferBytes / 1048576.0, std::filesystem::exists(file) ? 1u : 0u);
            if (recorder.Recording()) {
                Expect(state.rgbConversionMs <= state.rgbBudgetMs * .75,
                    "an admitted host has measured headroom without lowering selected FPS");
                recorder.Stop(); WaitIdle(recorder);
            } else {
                Expect(state.phase == Phase::Failed && state.result == llcv::recording::RgbRecordingTooSlow &&
                    !state.playable && !std::filesystem::exists(file),
                    "slow RGB admission fails before any recording file is created");
                for (bool english : {false, true})
                    Expect(!presentation::Build(state, english).canOpenVideo,
                        "real rejected preflight never enables a nonexistent video");
            }
        }

        const auto occupiedFolder = temporary.Path(L"not-a-folder");
        Sentinel(occupiedFolder);
        recorder.Configure(video, audio, {}, false, options);
        Expect(recorder.Start((occupiedFolder / L"recording.mp4").wstring()), "invalid folder is checked by worker");
        WaitIdle(recorder);
        state = recorder.GetSnapshot();
        Expect(state.phase == Phase::Failed && state.failure == Failure::StorageUnavailable && !state.playable,
               "invalid folder is distinguished from encoder failure");
        Expect(SentinelPreserved(occupiedFolder), "invalid folder failure does not alter existing file");

        const auto existing = temporary.Path(L"existing.mp4");
        Sentinel(existing);
        Expect(recorder.Start(existing.wstring()), "existing target is checked asynchronously");
        WaitIdle(recorder);
        state = recorder.GetSnapshot();
        Expect(state.phase == Phase::Failed && !state.playable && FAILED(state.result),
               "existing target is not marked as a saved recording");
        Expect(SentinelPreserved(existing), "refusing an existing output preserves its exact bytes");

        const auto cancelled = temporary.Path(L"cancelled-start.mp4");
        Expect(recorder.Start(cancelled.wstring()), "recording can start after a failed attempt");
        recorder.Stop();
        WaitIdle(recorder);
        state = recorder.GetSnapshot();
        Expect(!state.busy && !recorder.Recording() && !state.playable && state.phase==Phase::Cancelled &&
               state.path.empty() && state.failure==Failure::None && SUCCEEDED(state.result) &&
               !std::filesystem::exists(cancelled),
               "stop during initialization cancels without a save error or an empty file");

        // Wait until a file definitely exists, but admit no samples.
        const auto empty=temporary.Path(L"cancelled-empty.mp4");
        Expect(recorder.Start(empty.wstring()),"start empty recording");
        if(WaitRecording(recorder)){
            Expect(std::filesystem::exists(empty),"empty file exists before cancellation");
            recorder.Stop();WaitIdle(recorder);state=recorder.GetSnapshot();
            Expect(state.phase==Phase::Cancelled && state.path.empty() && !state.playable &&
                   !std::filesystem::exists(empty) && SentinelPreserved(existing),
                   "cancellation removes only the worker's own unstarted file");
        }
#ifdef LLCV_RECORDING_MODERN_MP4
        const auto cancelBase=temporary.Path(L"cancel-split.mp4");
        const auto cancelFirst=temporary.Path(L"cancel-split-001.mp4");
        const auto cancelNext=temporary.Path(L"cancel-split-002.mp4");
        Sentinel(cancelBase);Sentinel(cancelNext);
        auto cancelOptions=options;cancelOptions.splitMode=llcv::recording::SplitMode::Time;cancelOptions.splitSeconds=30;
        Expect(recorder.Start(cancelBase.wstring(),&cancelOptions),"start cancelled split recording");
        if(WaitRecording(recorder)){
            Expect(std::filesystem::exists(cancelFirst),"split part one exists before cancellation");
            recorder.Stop();WaitIdle(recorder);state=recorder.GetSnapshot();
            Expect(state.phase==Phase::Cancelled && !std::filesystem::exists(cancelFirst) &&
                   SentinelPreserved(cancelBase) && SentinelPreserved(cancelNext),
                   "empty split cancellation never touches the base or adjacent parts");
        }
#endif

        const auto complete = temporary.Path(L"complete.mp4");
        Expect(recorder.Start(complete.wstring(),&options), "recording can restart after startup cancellation");
        if (WaitRecording(recorder)) {
            const auto busyRejected = temporary.Path(L"busy-rejected.mp4");
            Expect(!recorder.Start(busyRejected.wstring()), "busy recorder refuses a second session");
            Expect(recorder.GetSnapshot().path == complete.wstring() && !std::filesystem::exists(busyRejected),
                   "rejected overlapping start does not replace active path or create an output");
            recorder.Configure(invalid, audio, {}, false, options);
            Feed(recorder, 60, true);
        }
        recorder.Stop();
        const auto stopped = recorder.GetSnapshot();
        Expect(!recorder.Recording() &&
               (stopped.phase == Phase::Finalizing || stopped.phase == Phase::Saved || stopped.phase == Phase::Failed),
               "stop ends sample acceptance before file completion");
        if (stopped.busy) Expect(!presentation::Build(stopped, false).canOpenVideo,
                                "finalizing file is not openable");
        // Repeated stop requests can race the worker's terminal publication.
        // They must never turn a completed Saved/Failed phase back to Finalizing.
        std::thread repeatedStop([&] {
            const auto began = GetTickCount64();
            while (recorder.Busy() && GetTickCount64() - began < 15000) {
                recorder.Stop(); std::this_thread::yield();
            }
            recorder.Stop();
        });
        const bool stopFinished = WaitFor([&] { return !recorder.Busy(); });
        repeatedStop.join();
        Expect(stopFinished, "repeated stop remains bounded");
        state = recorder.GetSnapshot();
        Expect(state.phase == Phase::Saved && SUCCEEDED(state.result) && SUCCEEDED(state.finalizeResult),
               "successful recording distinguishes saved from simply stopped");
        Expect(state.playable && presentation::Build(state, true).canOpenVideo,
               "only verified completed video enables the open action");
        Expect(std::filesystem::file_size(complete) > 0,
               "completed recording file is nonempty");
        Sleep(40);
        Expect(state.elapsedMs == stopped.elapsedMs && recorder.GetSnapshot().elapsedMs == state.elapsedMs,
               "elapsed recording time freezes at stop instead of including finalization/idle time");

        {
            auto changingVideo=video;
            changingVideo.fps=60;
            Recorder changing;
            for (const int cap : {60, 0}) {
                auto rateOptions=options;
                rateOptions.maxFps=cap;
                changing.Configure(changingVideo,audio,{},false,rateOptions);
                const auto file=temporary.Path(cap ? L"rate-capped.mp4" : L"rate-native.mp4");
                Expect(changing.Start(file.wstring()), "start 60 Hz recording before HDMI change");
                if (!WaitRecording(changing)) continue;
                Feed(changing,12,false,true,true,0,60);
                Feed(changing,24,false,true,true,2'000'000,120,120);
                Feed(changing,12,false,true,true,4'000'000,60,60);
                changing.Stop();
                WaitIdle(changing);
                Expect(changing.GetSnapshot().playable, "recording remains playable across 60/120/60 Hz");
                Expect(llcv::recording::RecorderTestAccess::VideoSamples(changing)==(cap ? 36u : 48u),
                       "60 fps ceiling stays active after HDMI change; Match capture stays uncapped");
            }
        }
        const auto resume=temporary.Path(L"video-delayed-after-resume.mp4");
        Expect(recorder.Start(resume.wstring(),&options),"start delayed resume");
        if(WaitRecording(recorder)){
            Feed(recorder,12,false);
            Expect(recorder.SetPaused(true),"pause before delayed video");
            const auto frozen=recorder.GetSnapshot().elapsedMs;
            Expect(recorder.SetPaused(false),"resume for delayed video");
            // More than two complete PCM rings. The last packet straddles the
            // first returning video by 5 ms, so only its suffix must survive.
            FeedAudioOnly(recorder,10000000,65);
            Expect(recorder.Recording(),"missing video after resume does not overflow PCM delivery");
            const auto waiting=recorder.GetSnapshot();
            Expect(!waiting.paused && waiting.elapsedMs==frozen,
                   "resume accepts input but the timer excludes all audio-only waiting time");
            Feed(recorder,18,false,true,true,16450000);
            Expect(recorder.GetSnapshot().elapsedMs>frozen+100,"a returning video restarts the clock");
            Expect(recorder.SetPaused(true),"pause after successful resume");
            const auto secondCut=recorder.GetSnapshot().elapsedMs;
            Expect(recorder.SetPaused(false),"resume with small audio packets");
            // Test a 24 fps frame's worth of leading 2 ms packets: the first
            // of 21 retained packets overlaps the returning video timestamp.
            FeedAudioOnly(recorder,30000000,65,2);
            Expect(recorder.GetSnapshot().elapsedMs==secondCut,"each resume waits for its own first frame");
            constexpr LONGLONG pcmEnd=30000000+65*20000;
            Feed(recorder,1,false,false,true,pcmEnd-10000000/24);
            Feed(recorder,12,false,true,true,pcmEnd);
            recorder.Stop();WaitIdle(recorder);state=recorder.GetSnapshot();
            Expect(state.phase==Phase::Saved && state.playable &&
                   llcv::recording::RecorderTestAccess::AudioSamples(recorder)==12+1+18+21+12,
                   "both resume cuts retain every overlapping PCM packet and discard only older audio");
        }

        const auto pausedFile=temporary.Path(L"paused-stop.mp4");
        Expect(!recorder.SetPaused(true),"idle pause rejected");
        Expect(recorder.Start(pausedFile.wstring(),&options),"start stop-while-paused scenario");
        if(WaitRecording(recorder)){
            Feed(recorder,30,false);
            Expect(recorder.SetPaused(true)&&recorder.SetPaused(true),"pause is idempotent");
            auto frozen=recorder.GetSnapshot();
            Sleep(60);
            Expect(recorder.GetSnapshot().elapsedMs==frozen.elapsedMs,"paused elapsed time freezes");
            Expect(recorder.SetPaused(false),"resume before video loss");
            FeedAudioOnly(recorder,20000000,8);
            Expect(recorder.SetPaused(true) && recorder.SetPaused(false),
                   "pause and resume again before the first video returns");
            FeedAudioOnly(recorder,30000000,8);
            Expect(recorder.GetSnapshot().elapsedMs==frozen.elapsedMs,
                   "empty resumed epochs never advance elapsed time");
            Expect(recorder.SetPaused(true),"pause before final stop");
            recorder.Stop();
            Expect(!recorder.SetPaused(false),"resume after stop rejected");
            WaitIdle(recorder);
            auto ended=recorder.GetSnapshot();
            Expect(ended.phase==Phase::Saved&&ended.playable&&!ended.paused,"stop paused saves existing media");
            Expect(ended.elapsedMs==frozen.elapsedMs,"stop paused excludes paused wall time");
        }

        // A real invalid input callback exercises recoverable partial output,
        // without adding production-only fault injection or depending on disk size.
        const auto partial = temporary.Path(L"partial-input-error.mp4");
#ifdef LLCV_RECORDING_MODERN_MP4
        const auto splitBase=temporary.Path(L"split-collision.mp4");
        const auto splitFirst=temporary.Path(L"split-collision-001.mp4");
        const auto splitOccupied=temporary.Path(L"split-collision-002.mp4");
        Sentinel(splitOccupied);
        auto splitOptions=options;splitOptions.splitMode=llcv::recording::SplitMode::Time;splitOptions.splitSeconds=1;
        Expect(recorder.Start(splitBase.wstring(),&splitOptions),"start split collision scenario");
        if(WaitRecording(recorder))Feed(recorder,120,false,true,false);
        recorder.Stop();WaitIdle(recorder);state=recorder.GetSnapshot();
        Expect(FAILED(state.result)&&state.playable&&state.path==splitFirst.wstring(),"split creation failure preserves playable current file");
        Expect(SentinelPreserved(splitOccupied),"split never overwrites next part");
#endif
        auto invalidOptions=options;invalidOptions.maxFps=41;
        Expect(!recorder.Start(partial.wstring(),&invalidOptions),"live start validates freshly supplied options");
        Expect(recorder.Start(partial.wstring(),&options), "next start accepts current tab options without reconfiguring capture");
        state = recorder.GetSnapshot();
        Expect(!state.playable && state.path == partial.wstring() && !presentation::Build(state, true).canOpenVideo,
               "new session clears the previous saved file's openability");
        if (WaitRecording(recorder)) {
            Feed(recorder, 36, false);
            recorder.Push(true, nullptr);
        }
        WaitIdle(recorder);
        state = recorder.GetSnapshot();
        Expect(state.phase == Phase::Failed && state.failure == Failure::InvalidInput && FAILED(state.result),
               "input callback failure remains distinct from file finalization result");
        Expect(SUCCEEDED(state.finalizeResult) && state.playable && presentation::Build(state, false).canOpenVideo,
               "usable partial recording remains openable after an input failure");
        recorder.Push(true, nullptr); recorder.Push(false, nullptr);
        Expect(recorder.GetSnapshot().result == state.result, "callbacks after stop are cheap no-ops preserving terminal result");

        const auto noAudio = temporary.Path(L"missing-audio.mp4");
        Expect(recorder.Start(noAudio.wstring()), "start incomplete-stream failure scenario");
        if (WaitRecording(recorder)) {
            Feed(recorder, 12, false, false);
            recorder.Push(false, nullptr);
        }
        WaitIdle(recorder);
        state = recorder.GetSnapshot();
        Expect(state.result == E_INVALIDARG && state.failure == Failure::InvalidInput,
               "first input failure survives a later missing-stream finalization failure");
        Expect(FAILED(state.finalizeResult) && !state.playable &&
               !presentation::Build(state, true).canOpenVideo,
               "an incomplete recording is never offered as a normally saved video");

        recorder.Configure(invalid, audio, {}, false, options);
        Expect(!recorder.Start(invalidFile.wstring()), "invalid request after saved partial is rejected");
        state = recorder.GetSnapshot();
        Expect(!state.playable && state.path == invalidFile.wstring() && !presentation::Build(state, true).canOpenVideo,
               "failed new request never opens a previous session's saved file");
        recorder.Shutdown();
    } catch (HRESULT result) {
        std::printf("Unexpected HRESULT: 0x%08lX\n", static_cast<unsigned long>(result)); ++failures;
    } catch (const std::exception& error) {
        std::printf("Unexpected exception: %s\n", error.what()); ++failures;
    }
    MFShutdown(); CoUninitialize();
    std::printf("Recording state integration: %s\n", failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}
