#pragma once
#include "recording/RecordingStatus.h"
#include <cstdio>

namespace llcv::recording::presentation {
inline std::wstring Elapsed(uint64_t milliseconds) {
    const auto seconds=milliseconds/1000;
    wchar_t value[64]{};
    swprintf_s(value,L"%02llu:%02llu:%02llu",
        seconds/3600,seconds/60%60,seconds%60);
    return value;
}
inline const wchar_t* FailureText(Failure failure,bool english) {
    switch(failure) {
    case Failure::DiskFull:return english?L"Recording stopped: not enough disk space.":L"저장 공간이 부족해 녹화를 중단했습니다.";
    case Failure::WriteFailed:return english?L"Recording stopped: the file could not be written.":L"파일 쓰기 실패로 녹화를 중단했습니다.";
    case Failure::EncoderOverload:return english?L"Encoding or writing could not keep up.":L"인코딩·파일 저장 처리가 밀려 녹화를 중단했습니다.";
    case Failure::EncoderFailed:return english?L"Recording stopped: the encoder reported an error.":L"인코더 오류로 녹화를 중단했습니다.";
    case Failure::InvalidInput:return english?L"This input format cannot be recorded.":L"녹화할 수 없는 입력 형식입니다.";
    case Failure::StorageUnavailable:return english?L"The recording folder is unavailable.":L"녹화 저장 폴더를 사용할 수 없습니다.";
    case Failure::FinalizeFailed:return english?L"The recording file could not be finalized.":L"녹화 파일 마무리에 실패했습니다.";
    default:return english?L"Recording could not be completed.":L"녹화를 완료하지 못했습니다.";
    }
}
inline const wchar_t* InputRejectionText(HRESULT result,bool english) {
    switch (result) {
    case UnsupportedUyvyRecording:
        return english
            ? L"UYVY/HDYC supports playback and screenshots, but not recording.\r\nSelect NV12, YUY2, MJPEG, RGB24 or XRGB (RGB32)."
            : L"UYVY/HDYC는 재생·스크린샷만 지원합니다.\r\nNV12·YUY2·MJPEG·RGB24·XRGB(RGB32) 중 하나를 선택하세요.";
    case NoCaptureAudioRecording:
        return english
            ? L"Capture was started with video only, so there is no audio to record.\r\nRestart capture with a working capture audio device to record."
            : L"영상만으로 시작해 녹화할 오디오가 없습니다.\r\n녹화하려면 캡처 오디오 장치가 연결된 상태로 다시 시작하세요.";
    case UnsupportedAudioRecording:
        return english
            ? L"Recording requires 48 kHz, 16-bit stereo PCM capture audio.\r\nCheck the capture device's audio format."
            : L"녹화에는 48 kHz·16비트 PCM 스테레오 입력이 필요합니다.\r\n캡처 장치의 오디오 형식을 확인하세요.";
    case UnsupportedVideoRecording:
        return english
            ? L"This video input cannot be recorded.\r\nCheck the capture format, resolution and frame rate. Recording requires SDR."
            : L"지금 영상 입력은 녹화할 수 없습니다.\r\nSDR 입력인지 확인하고 캡처 포맷·해상도·프레임을 확인하세요.";
    default: return nullptr;
    }
}
struct View {
    std::wstring title,description;
    bool canOpenVideo=false,canOpenFolder=false;
};
inline View Build(const Snapshot& snapshot,bool english) {
    View result;
    switch(snapshot.phase) {
    case Phase::Starting:
        result.title=english?L"Preparing recording…":L"녹화 시작 중…";
        break;
    case Phase::Recording:
        result.title=snapshot.paused?(english?L"Ⅱ Recording paused":L"Ⅱ 녹화 일시정지"):(english?L"● Recording":L"● 녹화 중");
        break;
    case Phase::Finalizing:
        result.title=english?L"Finalizing recording…":L"마무리 중…";
        break;
    case Phase::Saved:
        result.title=english?L"Recording saved":L"저장 완료";
        break;
    case Phase::Failed:
        result.title=english?L"Recording stopped":L"녹화 중단";
        break;
    case Phase::Cancelled:
        return {english?L"Recording cancelled":L"녹화 취소", L""};
    default:
        result.title=english?L"Ready to record":L"녹화 대기";
        break;
    }
    result.canOpenVideo=!snapshot.busy && snapshot.playable && !snapshot.path.empty();
    result.canOpenFolder=!snapshot.busy && !snapshot.path.empty();
    if(snapshot.phase==Phase::Failed && snapshot.result==RgbRecordingTooSlow && !snapshot.busy){
        result.title=english?L"Adjust recording settings":L"녹화 설정 조정 필요";
        wchar_t message[512]{};
        swprintf_s(message,english?
            L"RGB conversion %.1f ms / frame budget %.1f ms.\r\nLower recording resolution or FPS and retry.\r\nNo recording file created. Playback continues.":
            L"RGB 변환 %.1fms / 프레임 예산 %.1fms.\r\n녹화 해상도·프레임 상한을 낮춰주세요.\r\n파일을 만들지 않았습니다. 재생은 계속됩니다.",
            snapshot.rgbConversionMs,snapshot.rgbBudgetMs);
        result.description=message;result.canOpenVideo=result.canOpenFolder=false;return result;
    }
    if(snapshot.phase==Phase::Failed && snapshot.failure==Failure::InvalidInput &&
       !snapshot.busy && !snapshot.playable) {
        if (const auto* reason=InputRejectionText(snapshot.result,english)) {
            // Rejected before creating a file; do not offer a path or imply damaged output.
            return {english?L"Recording unavailable":L"녹화할 수 없음", reason};
        }
    }
    if(snapshot.failure!=Failure::None || snapshot.phase==Phase::Failed) {
        if(snapshot.phase==Phase::Saved && snapshot.playable && !snapshot.busy)
            result.title=english?L"Recording stopped · file saved":L"녹화 중단 · 파일 저장됨";
        result.description=FailureText(snapshot.failure,english);
        if(snapshot.busy)result.description+=english?L"\r\nFinishing the recoverable part. Playback continues.":L"\r\n남은 파일을 마무리하고 있습니다. 재생은 계속됩니다.";
        else if(snapshot.playable && FAILED(snapshot.finalizeResult))result.description+=english?
            L"\r\nPart of the video can be opened. Check the final section.":
            L"\r\n일부 영상은 열 수 있습니다. 마지막 구간은 확인이 필요합니다.";
        else if(snapshot.playable)result.description+=english?L"\r\nThe saved portion is ready to open. Playback continues.":L"\r\n중단 전까지의 파일은 저장됐습니다. 재생은 계속됩니다.";
        else result.description+=english?L"\r\nThe remaining file is not verified. Playback continues.":L"\r\n남은 파일의 정상 저장은 확인되지 않았습니다. 재생은 계속됩니다.";
    }
    // A stale/unverified terminal status must never offer a misleading success.
    if(snapshot.phase==Phase::Saved && (snapshot.busy || !snapshot.playable)) {
        result.title=english?L"Checking recording…":L"녹화 파일 확인 중…";
        result.description=english?L"Open will be available after the file is checked.":L"파일 확인을 마치면 영상을 열 수 있습니다.";
    }
    return result;
}
}
