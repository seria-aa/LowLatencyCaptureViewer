#include "video/DirectShowVideoFormat.h"
#include "video/HdrPolicy.h"

#include <dvdmedia.h>
#include <dxva.h>
#include <mfapi.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
#include <limits>
#include <cstdio>

namespace llcv::video {
namespace {

template<class T>
void SafeRelease(T*& value) {
    if (value) {
        value->Release();
        value = nullptr;
    }
}

void FreeMediaType(AM_MEDIA_TYPE& mediaType) {
    if (mediaType.cbFormat != 0) {
        CoTaskMemFree(mediaType.pbFormat);
        mediaType.cbFormat = 0;
        mediaType.pbFormat = nullptr;
    }
    if (mediaType.pUnk) {
        mediaType.pUnk->Release();
        mediaType.pUnk = nullptr;
    }
}

void DeleteMediaType(AM_MEDIA_TYPE* mediaType) {
    if (!mediaType) return;
    FreeMediaType(*mediaType);
    CoTaskMemFree(mediaType);
}

bool SetVideoFrameDuration(AM_MEDIA_TYPE* mediaType,
                           REFERENCE_TIME frameDuration) {
    if (!mediaType || frameDuration <= 0) return false;
    if (mediaType->formattype == FORMAT_VideoInfo2 &&
        mediaType->cbFormat >= sizeof(VIDEOINFOHEADER2)) {
        auto* info = reinterpret_cast<VIDEOINFOHEADER2*>(mediaType->pbFormat);
        info->AvgTimePerFrame = frameDuration;
        return true;
    }
    if (mediaType->formattype == FORMAT_VideoInfo &&
        mediaType->cbFormat >= sizeof(VIDEOINFOHEADER)) {
        auto* info = reinterpret_cast<VIDEOINFOHEADER*>(mediaType->pbFormat);
        info->AvgTimePerFrame = frameDuration;
        return true;
    }
    if (mediaType->formattype == FORMAT_MPEG2Video &&
        mediaType->cbFormat >= FIELD_OFFSET(MPEG2VIDEOINFO, dwSequenceHeader)) {
        auto* info = reinterpret_cast<MPEG2VIDEOINFO*>(mediaType->pbFormat);
        info->hdr.AvgTimePerFrame = frameDuration;
        return true;
    }
    return false;
}

REFERENCE_TIME FrameDurationForRate(int fps) {
    return fps > 0 ? (10'000'000 + fps / 2) / fps : 0;
}

bool FrameRateAllowedByCaps(const VIDEO_STREAM_CONFIG_CAPS& caps, int fps) {
    const REFERENCE_TIME duration = FrameDurationForRate(fps);
    if (duration <= 0 || caps.MinFrameInterval <= 0 ||
        caps.MaxFrameInterval <= 0) {
        return false;
    }
    const REFERENCE_TIME minimum =
        std::min(caps.MinFrameInterval, caps.MaxFrameInterval);
    const REFERENCE_TIME maximum =
        std::max(caps.MinFrameInterval, caps.MaxFrameInterval);
    // 100ns rounding at a boundary (e.g. 240fps) must not hide that rate.
    return duration >= minimum - 1 &&
        (duration <= maximum || duration - maximum <= 1);
}

// A driver can describe timing with intervals alone. Keep the picker short
// for continuous ranges, but include the device's own integer endpoints.
template<class Visitor>
void VisitIntervalRates(const VIDEO_STREAM_CONFIG_CAPS& caps, Visitor visit) {
    if (caps.MinFrameInterval<=0 || caps.MaxFrameInterval<=0) return;
    const auto shortest=std::min(caps.MinFrameInterval,caps.MaxFrameInterval);
    const auto longest=std::max(caps.MinFrameInterval,caps.MaxFrameInterval);
    const int first=static_cast<int>(10'000'000/longest + (10'000'000%longest!=0));
    const int last=static_cast<int>(10'000'000/shortest);
    const auto offer=[&](int rate) {
        if (FrameRateAllowedByCaps(caps,rate)) visit(rate);
    };
    offer(first);
    if (last!=first) offer(last);
    for (const int rate : {24,25,30,40,50,60,90,100,120,144,165,180,200,240})
        if (rate!=first && rate!=last) offer(rate);
}

AM_MEDIA_TYPE* CloneMediaType(const AM_MEDIA_TYPE* source) {
    auto* copy = static_cast<AM_MEDIA_TYPE*>(CoTaskMemAlloc(sizeof(AM_MEDIA_TYPE)));
    if (!copy) return nullptr;
    *copy = *source;
    copy->pbFormat = nullptr;
    if (source->cbFormat) {
        copy->pbFormat = static_cast<BYTE*>(CoTaskMemAlloc(source->cbFormat));
        if (!copy->pbFormat) { CoTaskMemFree(copy); return nullptr; }
        std::memcpy(copy->pbFormat, source->pbFormat, source->cbFormat);
    }
    if (copy->pUnk) copy->pUnk->AddRef();
    return copy;
}

void LogQuery(LogCallback log, const wchar_t* stage, int index, HRESULT hr) {
    if (!log) return;
    wchar_t text[192]{};
    swprintf_s(text, L"[video-caps] %s index=%d result=0x%08X\n",
               stage, index, static_cast<unsigned>(hr));
    log(text);
}

// Shared BITMAPINFOHEADER lookup across the VideoInfo/VideoInfo2/MPEG2Video
// format blocks. Returns null for an unrecognized or undersized formattype.
const BITMAPINFOHEADER* ExtractBitmapInfoHeader(const AM_MEDIA_TYPE* mediaType) {
    if (!mediaType || !mediaType->pbFormat) return nullptr;
    if (mediaType->formattype == FORMAT_VideoInfo2 &&
        mediaType->cbFormat >= sizeof(VIDEOINFOHEADER2)) {
        return &reinterpret_cast<const VIDEOINFOHEADER2*>(mediaType->pbFormat)->bmiHeader;
    }
    if (mediaType->formattype == FORMAT_VideoInfo &&
        mediaType->cbFormat >= sizeof(VIDEOINFOHEADER)) {
        return &reinterpret_cast<const VIDEOINFOHEADER*>(mediaType->pbFormat)->bmiHeader;
    }
    if (mediaType->formattype == FORMAT_MPEG2Video &&
        mediaType->cbFormat >= FIELD_OFFSET(MPEG2VIDEOINFO, dwSequenceHeader)) {
        return &reinterpret_cast<const MPEG2VIDEOINFO*>(mediaType->pbFormat)->hdr.bmiHeader;
    }
    return nullptr;
}

// Geometry is useful for diagnostics even when LLCV cannot decode the subtype.
// Keep header bounds checking shared with the accepted-format path.
// topDown is the DIB row direction (negative biHeight = top-down); callers
// that only need magnitude-based geometry are unaffected by its value.
bool ReadVideoHeader(const AM_MEDIA_TYPE* mediaType, int& width, int& height,
                     REFERENCE_TIME& frameDuration, DWORD& imageBytes,
                     bool& topDown) {
    if (!mediaType || !mediaType->pbFormat || mediaType->majortype != MEDIATYPE_Video) return false;
    const BITMAPINFOHEADER* bitmap = nullptr;
    frameDuration = 0;
    if (mediaType->formattype == FORMAT_VideoInfo2 &&
        mediaType->cbFormat >= sizeof(VIDEOINFOHEADER2)) {
        const auto* info = reinterpret_cast<const VIDEOINFOHEADER2*>(mediaType->pbFormat);
        bitmap = &info->bmiHeader;
        frameDuration = info->AvgTimePerFrame;
    } else if (mediaType->formattype == FORMAT_VideoInfo &&
               mediaType->cbFormat >= sizeof(VIDEOINFOHEADER)) {
        const auto* info = reinterpret_cast<const VIDEOINFOHEADER*>(mediaType->pbFormat);
        bitmap = &info->bmiHeader;
        frameDuration = info->AvgTimePerFrame;
    } else if (mediaType->formattype == FORMAT_MPEG2Video &&
               mediaType->cbFormat >= FIELD_OFFSET(MPEG2VIDEOINFO, dwSequenceHeader)) {
        const auto* info = reinterpret_cast<const MPEG2VIDEOINFO*>(mediaType->pbFormat);
        bitmap = &info->hdr.bmiHeader;
        frameDuration = info->hdr.AvgTimePerFrame;
    }
    if (!bitmap || bitmap->biHeight == (std::numeric_limits<LONG>::min)()) return false;
    width = static_cast<int>(bitmap->biWidth);
    height = std::abs(static_cast<int>(bitmap->biHeight));
    imageBytes = bitmap->biSizeImage;
    topDown = bitmap->biHeight < 0;
    return width > 0 && height > 0;
}

std::wstring SubtypeName(const GUID& subtype) {
    GUID fourccShape = MEDIASUBTYPE_YUY2;
    fourccShape.Data1 = subtype.Data1;
    if (subtype == fourccShape) {
        wchar_t fourcc[5]{};
        bool printable = true;
        for (unsigned i = 0; i != 4; ++i) {
            const auto value = (subtype.Data1 >> (i * 8)) & 0xff;
            printable &= value >= 0x20 && value <= 0x7e;
            fourcc[i] = static_cast<wchar_t>(value);
        }
        if (printable) return fourcc;
    }
    // RGB and vendor-defined GUIDs must not be mislabeled as FourCC values.
    wchar_t guid[40]{};
    StringFromGUID2(subtype, guid, static_cast<int>(std::size(guid)));
    return guid;
}

void LogRejectedMode(LogCallback log, int index, const AM_MEDIA_TYPE* mediaType,
                     const wchar_t* reason) {
    if (!log || !mediaType) return;
    int width = 0, height = 0;
    REFERENCE_TIME duration = 0;
    DWORD bytes = 0;
    bool topDown = true;
    const bool header = ReadVideoHeader(mediaType, width, height, duration, bytes, topDown);
    wchar_t guid[40]{};
    StringFromGUID2(mediaType->subtype, guid, static_cast<int>(std::size(guid)));
    const auto* bitmap = ExtractBitmapInfoHeader(mediaType);
    DWORD masks[3]{};
    bool haveMasks = false;
    if (bitmap && bitmap->biCompression == BI_BITFIELDS) {
        const size_t offset = reinterpret_cast<const BYTE*>(bitmap) - mediaType->pbFormat;
        // Only the supported base header has trailing masks. Never follow a
        // driver-supplied biSize pointer outside its validated format block.
        if (bitmap->biSize == sizeof(BITMAPINFOHEADER) &&
            offset + sizeof(BITMAPINFOHEADER) + sizeof(masks) <= mediaType->cbFormat) {
            std::memcpy(masks, reinterpret_cast<const BYTE*>(bitmap) + sizeof(BITMAPINFOHEADER), sizeof(masks));
            haveMasks = true;
        }
    }
    wchar_t text[768]{};
    swprintf_s(text, L"[video-caps] rejected entry=%d reason=%s subtype=%s guid=%s "
        L"size=%dx%d duration=%lld (100ns) header=%s formatBytes=%lu "
        L"biSize=%lu bpp=%u planes=%u compression=0x%08lX imageBytes=%lu "
        L"masks=%s:%08lX/%08lX/%08lX\n", index, reason,
        SubtypeName(mediaType->subtype).c_str(), guid, width, height, duration,
        header ? L"valid" : L"unavailable", mediaType->cbFormat,
        bitmap ? bitmap->biSize : 0ul, bitmap ? unsigned(bitmap->biBitCount) : 0u,
        bitmap ? unsigned(bitmap->biPlanes) : 0u,
        bitmap ? bitmap->biCompression : 0ul, bitmap ? bitmap->biSizeImage : 0ul,
        haveMasks ? L"present" : L"unavailable", masks[0], masks[1], masks[2]);
    log(text);
}

void LogMode(LogCallback log, int index, VideoPixelFormat format, int width,
             int height, REFERENCE_TIME duration, const VIDEO_STREAM_CONFIG_CAPS& caps) {
    if (!log) return;
    wchar_t text[256]{};
    swprintf_s(text, L"[video-caps] entry=%d %s %dx%d duration=%lld interval=%lld~%lld (100ns)\n",
        index, PixelFormatName(format), width, height, duration,
        caps.MinFrameInterval, caps.MaxFrameInterval);
    log(text);
}

const wchar_t* DirectShowTransferName(UINT value) {
    switch (value) {
    case 5: return L"BT.709";
    case 12: return L"BT.2020 constant";
    case 13: return L"BT.2020";
    case 15: return L"PQ/ST.2084";
    case 16: return L"HLG";
    default: return value == 0 ? L"unknown" : L"unrecognized";
    }
}

const wchar_t* DirectShowPrimariesName(UINT value) {
    switch (value) {
    case 2: return L"BT.709";
    case 9: return L"BT.2020";
    case 11: return L"DCI-P3";
    default: return value == 0 ? L"unknown" : L"unrecognized";
    }
}

int PixelFormatRank(VideoPixelFormat format) {
    switch (format) {
    case VideoPixelFormat::Nv12: return 0;
    case VideoPixelFormat::Yuy2: return 1;
    case VideoPixelFormat::Uyvy: return 2;
    case VideoPixelFormat::P010: return 3;
    case VideoPixelFormat::Mjpeg: return 4;
    case VideoPixelFormat::Rgb24: return 5;
    case VideoPixelFormat::Rgb32: return 6;
    default: return 7;
    }
}

}  // namespace

const wchar_t* PixelFormatName(VideoPixelFormat format) {
    switch (format) {
    case VideoPixelFormat::Mjpeg: return L"MJPEG";
    case VideoPixelFormat::Yuy2: return L"YUY2";
    case VideoPixelFormat::Nv12: return L"NV12";
    case VideoPixelFormat::P010: return L"P010";
    case VideoPixelFormat::Uyvy: return L"UYVY";
    case VideoPixelFormat::Rgb32: return L"XRGB (RGB32)";
    case VideoPixelFormat::Rgb24: return L"RGB24";
    default: return L"Auto";
    }
}

bool IsCompressedVideoFormat(VideoPixelFormat format) {
    return format == VideoPixelFormat::Mjpeg;
}

bool IsAutoSelectableVideoFormat(VideoPixelFormat format) {
    return format == VideoPixelFormat::Nv12 ||
           format == VideoPixelFormat::Yuy2 || format == VideoPixelFormat::Uyvy;
}

int FasterMjpegRate(const std::vector<PixelFormatSupport>& modes) {
    int raw = 0, uyvy = 0, jpeg = 0;
    for (const auto& mode : modes) {
        if (mode.format == VideoPixelFormat::Uyvy)
            uyvy = (std::max)(uyvy, mode.selectedFps);
        else if (IsAutoSelectableVideoFormat(mode.format))
            raw = (std::max)(raw, mode.selectedFps);
        else if (mode.format == VideoPixelFormat::Mjpeg)
            jpeg = (std::max)(jpeg, mode.selectedFps);
    }
    if (!raw) raw = uyvy;
    return raw < 60 && jpeg > raw ? jpeg : 0;
}

VideoPixelFormat PixelFormatFromSubtype(const GUID& subtype) {
    if (subtype == MEDIASUBTYPE_NV12) return VideoPixelFormat::Nv12;
    if (subtype == MEDIASUBTYPE_YUY2) return VideoPixelFormat::Yuy2;
    if (subtype == MEDIASUBTYPE_UYVY || subtype == kMediaSubtypeHdyc) return VideoPixelFormat::Uyvy;
    if (subtype == MEDIASUBTYPE_MJPG || subtype == MFVideoFormat_MJPG) {
        return VideoPixelFormat::Mjpeg;
    }
    if (subtype == MFVideoFormat_P010) return VideoPixelFormat::P010;
    if (subtype == MEDIASUBTYPE_RGB32) return VideoPixelFormat::Rgb32;
    if (subtype == MEDIASUBTYPE_RGB24) return VideoPixelFormat::Rgb24;
    return VideoPixelFormat::Auto;
}

bool VideoFormatDetails(const AM_MEDIA_TYPE* mediaType, int& width,
                        int& height, REFERENCE_TIME& frameDuration,
                        DWORD& imageBytes, VideoPixelFormat* pixelFormat,
                        bool* topDown) {
    if (!mediaType || !mediaType->pbFormat || mediaType->majortype != MEDIATYPE_Video) return false;
    const VideoPixelFormat detected = PixelFormatFromSubtype(mediaType->subtype);
    if (detected == VideoPixelFormat::Auto) return false;
    if (pixelFormat) *pixelFormat = detected;
    bool headerTopDown = true;
    const bool ok = ReadVideoHeader(mediaType, width, height, frameDuration, imageBytes, headerTopDown);
    // Only RGB formats track a genuine bottom-up/top-down distinction; YUV/
    // MJPEG normalize to top-down so a sign-only reannouncement is never
    // treated as a format change (see MatchesVideoSampleFormat).
    const bool isRgb = detected == VideoPixelFormat::Rgb32 || detected == VideoPixelFormat::Rgb24;
    if (ok && topDown) *topDown = isRgb ? headerTopDown : true;
    return ok;
}

HRESULT ValidateVideoLayout(const AM_MEDIA_TYPE* mediaType,
    int expectedWidth, int expectedHeight, VideoPixelFormat expectedFormat,
    DWORD& imageBytes, UINT32& stride, int& fps, LogCallback logCallback) {
    const auto reject = [&](const wchar_t* reason) {
        LogRejectedMode(logCallback, -1, mediaType, reason);
        return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    };
    int width = 0, height = 0;
    REFERENCE_TIME duration = 0;
    DWORD bytes = 0;
    VideoPixelFormat format = VideoPixelFormat::Auto;
    if (!VideoFormatDetails(mediaType, width, height, duration, bytes, &format) ||
        width != expectedWidth || height != expectedHeight || format != expectedFormat ||
        duration < 0 || duration > 10'000'000 || (duration == 0 && fps <= 0))
        return reject(L"geometry-format-or-timing");
    UINT32 rowPitch = 0;
    if (!IsCompressedVideoFormat(format)) {
        if (format == VideoPixelFormat::Rgb32 || format == VideoPixelFormat::Rgb24) {
            // Packed single-plane RGB has no chroma subsampling: unlike YUV,
            // odd width/height are fine and rows are not a 4:2:0 1.5x count.
            const bool isRgb32 = format == VideoPixelFormat::Rgb32;
            const BITMAPINFOHEADER* bitmap = ExtractBitmapInfoHeader(mediaType);
            if (!bitmap) return reject(L"rgb-missing-bitmap-header");
            if (bitmap->biSize != sizeof(BITMAPINFOHEADER)) return reject(L"rgb-header-size");
            if (bitmap->biBitCount != (isRgb32 ? 32 : 24)) return reject(L"rgb-bit-depth");
            if (bitmap->biPlanes != 1) return reject(L"rgb-plane-count");
            // RGB32 additionally accepts BI_BITFIELDS with the standard
            // 0x00FF0000/0x0000FF00/0x000000FF R/G/B masks (same byte order
            // as BI_RGB); RGB24 has no verified bitfield-mask contract and
            // always requires plain BI_RGB. Any other mask/compression value
            // is an unverified channel layout and stays explicitly rejected.
            if (isRgb32 && bitmap->biCompression == BI_BITFIELDS) {
                constexpr DWORD kRedMask = 0x00FF0000u, kGreenMask = 0x0000FF00u, kBlueMask = 0x000000FFu;
                const auto* afterHeader = reinterpret_cast<const BYTE*>(bitmap) + bitmap->biSize;
                const size_t masksOffset = afterHeader - mediaType->pbFormat;
                if (masksOffset + 3 * sizeof(DWORD) > mediaType->cbFormat)
                    return reject(L"rgb-masks-truncated");
                DWORD masks[3];
                std::memcpy(masks, afterHeader, sizeof(masks));
                if (masks[0] != kRedMask || masks[1] != kGreenMask || masks[2] != kBlueMask)
                    return reject(L"rgb-channel-masks");
            } else if (bitmap->biCompression != BI_RGB) {
                return reject(L"rgb-compression");
            }
            const uint64_t rows = height;
            // RGB32's 4 bytes/pixel is always DWORD-aligned already; RGB24's
            // 3 bytes/pixel must be rounded up to the next DWORD boundary.
            const uint64_t minimumPitch = isRgb32 ? uint64_t(width) * 4
                : (uint64_t(width) * 3 + 3) & ~uint64_t(3);
            const uint64_t minimumBytes = rows * minimumPitch;
            if (minimumBytes > (std::numeric_limits<LONG>::max)() ||
                (bytes && (bytes < minimumBytes || bytes > static_cast<DWORD>((std::numeric_limits<LONG>::max)()))))
                return reject(L"rgb-image-size");
            if (!bytes) bytes = static_cast<DWORD>(minimumBytes);
            // biSizeImage must be an exact whole number of DWORD-aligned
            // rows; a remainder or non-4-byte pitch means the declared size
            // cannot be a real per-row stride and must not be accepted as one.
            if (bytes % rows != 0) return reject(L"rgb-row-remainder");
            const uint64_t pitch = bytes / rows;
            if (pitch < minimumPitch || (pitch & 3)) return reject(L"rgb-row-alignment");
            rowPitch = static_cast<UINT32>(pitch);
        } else {
            const bool packed422 = format == VideoPixelFormat::Yuy2 || format == VideoPixelFormat::Uyvy;
            if ((width & 1) || (!packed422 && (height & 1)))
                return reject(L"yuv-subsampled-dimensions");
            const uint64_t rows = packed422 ? height : uint64_t(height) * 3 / 2;
            const uint64_t minimumPitch = uint64_t(width) * (format == VideoPixelFormat::Nv12 ? 1 : 2);
            const uint64_t minimumBytes = rows * minimumPitch;
            if (minimumBytes > (std::numeric_limits<LONG>::max)() ||
                (bytes && (bytes < minimumBytes || bytes > static_cast<DWORD>((std::numeric_limits<LONG>::max)()))))
                return reject(L"yuv-image-size");
            if (!bytes) bytes = static_cast<DWORD>(minimumBytes);
            const uint64_t pitch = bytes / rows;
            if (pitch < minimumPitch || (format != VideoPixelFormat::Nv12 && (pitch & 1)))
                return reject(L"yuv-row-alignment");
            rowPitch = static_cast<UINT32>(pitch);
        }
    }
    imageBytes = bytes;
    stride = rowPitch;
    // A connected type may omit frame timing; preserve the negotiated rate.
    if (duration > 0) fps = static_cast<int>((10'000'000 + duration / 2) / duration);
    return S_OK;
}

bool ExtractDirectShowColorMetadata(
    const AM_MEDIA_TYPE* mediaType, CaptureColorMetadata& metadata) {
    metadata = {};
    if (!mediaType || !mediaType->pbFormat) return false;

    const VIDEOINFOHEADER2* info = nullptr;
    if (mediaType->formattype == FORMAT_VideoInfo2 &&
        mediaType->cbFormat >= sizeof(VIDEOINFOHEADER2)) {
        info = reinterpret_cast<const VIDEOINFOHEADER2*>(mediaType->pbFormat);
    } else if (mediaType->formattype == FORMAT_MPEG2Video &&
               mediaType->cbFormat >= sizeof(MPEG2VIDEOINFO)) {
        info = &reinterpret_cast<const MPEG2VIDEOINFO*>(mediaType->pbFormat)->hdr;
    }
    if (!info || (info->dwControlFlags & AMCONTROL_COLORINFO_PRESENT) == 0) {
        return false;
    }

    const DWORD flags = info->dwControlFlags;
    metadata.present = true;
    metadata.controlFlags = flags;
    metadata.chromaSubsampling = DXVA_ExtractExtColorData(
        flags, DXVA_VideoChromaSubsamplingMask,
        DXVA_VideoChromaSubsamplingShift);
    metadata.nominalRange = DXVA_ExtractExtColorData(
        flags, DXVA_NominalRangeMask, DXVA_NominalRangeShift);
    metadata.transferMatrix = DXVA_ExtractExtColorData(
        flags, DXVA_VideoTransferMatrixMask, DXVA_VideoTransferMatrixShift);
    metadata.lighting = DXVA_ExtractExtColorData(
        flags, DXVA_VideoLightingMask, DXVA_VideoLightingShift);
    metadata.primaries = DXVA_ExtractExtColorData(
        flags, DXVA_VideoPrimariesMask, DXVA_VideoPrimariesShift);
    metadata.transferFunction = DXVA_ExtractExtColorData(
        flags, DXVA_VideoTransFuncMask, DXVA_VideoTransFuncShift);
    return true;
}

bool ReadVideoSampleFormat(const AM_MEDIA_TYPE* mediaType, int fallbackFps,
                           VideoSampleFormat& result) {
    result = {};
    VideoSampleFormat next{};
    REFERENCE_TIME duration = 0;
    if (!VideoFormatDetails(mediaType, next.width, next.height, duration,
                            next.bytes, &next.format, &next.topDown)) return false;
    next.fps = fallbackFps;
    if (FAILED(ValidateVideoLayout(mediaType, next.width, next.height, next.format,
                                  next.bytes, next.stride, next.fps))) return false;
    const VIDEOINFOHEADER2* info2 = nullptr;
    if (mediaType->formattype == FORMAT_VideoInfo2)
        info2 = reinterpret_cast<const VIDEOINFOHEADER2*>(mediaType->pbFormat);
    else if (mediaType->formattype == FORMAT_MPEG2Video)
        info2 = &reinterpret_cast<const MPEG2VIDEOINFO*>(mediaType->pbFormat)->hdr;
    if (info2) {
        next.source = info2->rcSource; next.target = info2->rcTarget;
        next.interlace = info2->dwInterlaceFlags;
        next.aspectX = info2->dwPictAspectRatioX; next.aspectY = info2->dwPictAspectRatioY;
    } else {
        const auto* info = reinterpret_cast<const VIDEOINFOHEADER*>(mediaType->pbFormat);
        next.source = info->rcSource; next.target = info->rcTarget;
    }
    const auto normalizeRect = [&](RECT& rect) {
        if (IsRectEmpty(&rect)) rect = {0, 0, next.width, next.height};
    };
    normalizeRect(next.source); normalizeRect(next.target);
    if (!next.aspectX || !next.aspectY) {
        next.aspectX = next.width; next.aspectY = next.height;
    }
    ExtractDirectShowColorMetadata(mediaType, next.color);
    next.valid = true;
    result = next;
    return true;
}

bool MatchesVideoSampleFormat(const AM_MEDIA_TYPE* mediaType,
                              const VideoSampleFormat& expected) {
    VideoSampleFormat actual{};
    if (!expected.valid || !ReadVideoSampleFormat(mediaType, expected.fps, actual)) return false;
    if (actual.format == VideoPixelFormat::P010)
        actual.color = llcv::hdr::ConnectedMetadata(expected.color, actual.color);
    else {
        auto merged = expected.color;
        MergeDirectShowColorMetadata(merged, actual.color);
        actual.color = merged;
    }
    const auto normalizedColor = [](const VideoSampleFormat& value) {
        auto color = value.color;
        if (value.format == VideoPixelFormat::P010) {
            const auto hdr = llcv::hdr::ResolveInput(color, false);
            if (hdr.kind == llcv::hdr::InputKind::Hdr10) {
                // Untagged assumed HDR -> explicitly confirmed identical HDR
                // is not a format change. Match the production default policy.
                color.primaries = 9; color.transferFunction = 15;
                color.transferMatrix = 4; color.nominalRange = 2;
                color.chromaSubsampling = hdr.colorSpace ==
                    DXGI_COLOR_SPACE_YCBCR_STUDIO_G2084_LEFT_P2020 ? 5u : 7u;
            }
        }
        return color;
    };
    const auto a = normalizedColor(actual);
    const auto b = normalizedColor(expected);
    // Ignore allocation hints for MJPEG (individual compressed sizes vary),
    // diagnostic lighting/reserved flags, and equivalent aspect-ratio spelling.
    // Unknown fields retain startup's effective metadata, as on connection.
    // Explicitly changed color declarations must not use stale interpretation.
    return actual.format == expected.format && actual.width == expected.width &&
        actual.height == expected.height && actual.fps == expected.fps &&
        actual.stride == expected.stride && actual.topDown == expected.topDown &&
        (IsCompressedVideoFormat(actual.format) || actual.bytes == expected.bytes) &&
        actual.interlace == expected.interlace &&
        EqualRect(&actual.source, &expected.source) && EqualRect(&actual.target, &expected.target) &&
        uint64_t(actual.aspectX) * expected.aspectY == uint64_t(expected.aspectX) * actual.aspectY &&
        a.chromaSubsampling == b.chromaSubsampling && a.nominalRange == b.nominalRange &&
        a.transferMatrix == b.transferMatrix && a.primaries == b.primaries &&
        a.transferFunction == b.transferFunction;
}

void MergeDirectShowColorMetadata(
    CaptureColorMetadata& destination,
    const CaptureColorMetadata& overrideValues) {
    if (!overrideValues.present) return;
    destination.present = true;
    destination.controlFlags = overrideValues.controlFlags;
    if (overrideValues.chromaSubsampling != 0) {
        destination.chromaSubsampling = overrideValues.chromaSubsampling;
    }
    if (overrideValues.nominalRange != 0) {
        destination.nominalRange = overrideValues.nominalRange;
    }
    if (overrideValues.transferMatrix != 0) {
        destination.transferMatrix = overrideValues.transferMatrix;
    }
    if (overrideValues.lighting != 0) {
        destination.lighting = overrideValues.lighting;
    }
    if (overrideValues.primaries != 0) {
        destination.primaries = overrideValues.primaries;
    }
    if (overrideValues.transferFunction != 0) {
        destination.transferFunction = overrideValues.transferFunction;
    }
}

void LogDirectShowColorMetadata(
    const wchar_t* source, const CaptureColorMetadata& metadata,
    LogCallback logCallback) {
    if (!logCallback) return;
    wchar_t message[512]{};
    if (!metadata.present) {
        swprintf_s(
            message,
            L"[video-color] DirectShow color info (%s): unavailable.\n",
            source ? source : L"unknown");
        logCallback(message);
        return;
    }
    swprintf_s(
        message,
        L"[video-color] DirectShow color info (%s): flags=0x%08X, "
        L"primaries=%u (%s), transfer=%u (%s), matrix=%u, range=%u%s.\n",
        source ? source : L"unknown",
        static_cast<unsigned>(metadata.controlFlags), metadata.primaries,
        DirectShowPrimariesName(metadata.primaries), metadata.transferFunction,
        DirectShowTransferName(metadata.transferFunction),
        metadata.transferMatrix, metadata.nominalRange,
        metadata.hdr10() ? L" [HDR10 candidate]" : L"");
    logCallback(message);
}

bool FindMatchingDirectShowColorMetadata(
    IPin* videoPin, VideoPixelFormat wantedFormat, int wantedWidth,
    int wantedHeight, int wantedFps, CaptureColorMetadata& metadata,
    const GUID* wantedSubtype) {
    metadata = {};
    if (!videoPin) return false;
    IAMStreamConfig* config = nullptr;
    HRESULT hr = videoPin->QueryInterface(IID_PPV_ARGS(&config));
    if (FAILED(hr)) return false;

    int count = 0;
    int capBytes = 0;
    hr = config->GetNumberOfCapabilities(&count, &capBytes);
    if (FAILED(hr) || count < 0 ||
        (count > 0 && capBytes < static_cast<int>(sizeof(VIDEO_STREAM_CONFIG_CAPS)))) {
        SafeRelease(config);
        return false;
    }
    std::vector<BYTE> caps(capBytes > 0 ? static_cast<size_t>(capBytes) : 1);
    bool found = false;
    for (int i = 0; i < count && !found; ++i) {
        AM_MEDIA_TYPE* candidate = nullptr;
        if (FAILED(config->GetStreamCaps(i, &candidate, caps.data())) ||
            !candidate) {
            DeleteMediaType(candidate);
            continue;
        }
        int width = 0;
        int height = 0;
        REFERENCE_TIME duration = 0;
        DWORD bytes = 0;
        VideoPixelFormat format = VideoPixelFormat::Auto;
        const bool details = VideoFormatDetails(
            candidate, width, height, duration, bytes, &format);
        const int fps = duration > 0
            ? static_cast<int>((10'000'000 + duration / 2) / duration) : 0;
        CaptureColorMetadata candidateMetadata{};
        const bool hasColor =
            ExtractDirectShowColorMetadata(candidate, candidateMetadata);
        // UYVY and HDYC share byte layout, not necessarily color declarations.
        // Keep the existing lookup for older formats, but never borrow hints
        // from the other packed-422 subtype when the active subtype is known.
        const bool subtypeMatches = wantedFormat != VideoPixelFormat::Uyvy ||
            !wantedSubtype || candidate->subtype == *wantedSubtype;
        if (details && subtypeMatches && format == wantedFormat && width == wantedWidth &&
            height == wantedHeight && fps == wantedFps && hasColor) {
            metadata = candidateMetadata;
            found = true;
        }
        DeleteMediaType(candidate);
    }
    SafeRelease(config);
    return found;
}

bool IsRequestedFrameRate(const AM_MEDIA_TYPE* mediaType, int fps) {
    if (fps <= 0 || fps > 10'000'000) return false;
    int width = 0, height = 0;
    REFERENCE_TIME duration = 0;
    DWORD bytes = 0;
    const REFERENCE_TIME wantedDuration = FrameDurationForRate(fps);
    // Preserve the established 30/40fps tolerance. At higher rates a fixed
    // 100us window can accept a different nominal rate (e.g. 239 vs 240).
    // 0.2% still accepts 1000/1001 timing such as 59.94 and 119.88fps.
    const REFERENCE_TIME tolerance = fps == 30 || fps == 40 ? 1000 :
        std::clamp<REFERENCE_TIME>(wantedDuration / 500, 1, 1000);
    return VideoFormatDetails(mediaType, width, height, duration, bytes) &&
        duration > 0 && duration >= wantedDuration - tolerance &&
        duration <= wantedDuration + tolerance;
}

HRESULT ConfigureVideoPin(
    IPin* videoPin, int wantedWidth, int wantedHeight, int wantedFps,
    VideoPixelFormat wantedFormat, DWORD& imageBytes, UINT32& stride,
    int& configuredFps, VideoPixelFormat& configuredFormat,
    LogCallback logCallback, bool requestExactFps,
    CaptureColorMetadata* acceptedCandidateColor, bool allowUnlistedFps,
    GUID* acceptedCandidateSubtype, CaptureRateRange range, bool* driverRejectedFormat,
    bool preferAllowedRateIfMissing) {
    if (acceptedCandidateColor) *acceptedCandidateColor = {};
    if (acceptedCandidateSubtype) *acceptedCandidateSubtype = GUID_NULL;
    if (driverRejectedFormat) *driverRejectedFormat = false;
    if (!videoPin) return E_POINTER;
    if (requestExactFps && !range.Contains(wantedFps)) return E_INVALIDARG;
    if (allowUnlistedFps && !requestExactFps) return E_INVALIDARG;
    IAMStreamConfig* config = nullptr;
    HRESULT hr = videoPin->QueryInterface(IID_PPV_ARGS(&config));
    if (FAILED(hr)) return hr;

    int count = 0;
    int capBytes = 0;
    hr = config->GetNumberOfCapabilities(&count, &capBytes);
    if (FAILED(hr) || count < 0 ||
        capBytes < static_cast<int>(sizeof(VIDEO_STREAM_CONFIG_CAPS))) {
        LogQuery(logCallback, L"configure/count", count, FAILED(hr) ? hr : E_FAIL);
        SafeRelease(config);
        return FAILED(hr) ? hr : E_FAIL;
    }

    struct FormatCandidate {
        AM_MEDIA_TYPE* mediaType = nullptr;
        int fps = 0;
        DWORD imageBytes = 0;
        VideoPixelFormat format = VideoPixelFormat::Nv12;
        bool unlistedProbe = false;
    };
    std::vector<BYTE> caps(static_cast<size_t>(capBytes));
    std::vector<FormatCandidate> candidates;
    for (int i = 0; i < count; ++i) {
        AM_MEDIA_TYPE* candidate = nullptr;
        hr = config->GetStreamCaps(i, &candidate, caps.data());
        if (FAILED(hr) || !candidate) {
            LogQuery(logCallback, L"configure/entry", i, FAILED(hr) ? hr : E_FAIL);
            DeleteMediaType(candidate);
            continue;
        }

        VIDEO_STREAM_CONFIG_CAPS streamCaps{};
        std::memcpy(&streamCaps, caps.data(), sizeof(streamCaps));
        int width = 0;
        int height = 0;
        REFERENCE_TIME duration = 0;
        DWORD bytes = 0;
        VideoPixelFormat format = VideoPixelFormat::Nv12;
        const bool details = VideoFormatDetails(
            candidate, width, height, duration, bytes, &format);
        int fps = duration > 0
            ? static_cast<int>((10'000'000 + duration / 2) / duration) : 0;
        const bool formatMatches = wantedFormat == VideoPixelFormat::Auto
            ? IsAutoSelectableVideoFormat(format) : format == wantedFormat;
        if (details && formatMatches && width == wantedWidth &&
            height == wantedHeight && duration >= 0) {
            LogMode(logCallback, i, format, width, height, duration, streamCaps);
            const bool rateAllowed = FrameRateAllowedByCaps(streamCaps, wantedFps);
            if (range.Contains(wantedFps) && fps != wantedFps &&
                (rateAllowed || (requestExactFps && allowUnlistedFps))) {
                auto* adjusted = CloneMediaType(candidate);
                if (adjusted && SetVideoFrameDuration(adjusted, FrameDurationForRate(wantedFps)))
                    candidates.push_back({adjusted, wantedFps, bytes, format, !rateAllowed});
                else DeleteMediaType(adjusted);
            }
            // A UVC default can be the slow end of a continuous range. A
            // 120 fps preset must not hide e.g. 60 when the default is 10.
            // Keep the native type as fallback if the driver rejects retiming.
            if (!requestExactFps && range.Contains(fps) && fps < wantedFps &&
                fps < 60 && !rateAllowed && IsAutoSelectableVideoFormat(format)) {
                int best = fps;
                VisitIntervalRates(streamCaps, [&](int rate) {
                    if (range.Contains(rate) && rate <= (std::min)(60, wantedFps) && rate > best)
                        best = rate;
                });
                if (best > fps) {
                    auto* adjusted = CloneMediaType(candidate);
                    if (adjusted && SetVideoFrameDuration(adjusted, FrameDurationForRate(best)))
                        candidates.push_back({adjusted, best, bytes, format});
                    else DeleteMediaType(adjusted);
                }
            }
            // With no usable default, Auto must still be able to select
            // a timing shown in the picker. Never relax an exact request.
            if (!range.Contains(fps) && !rateAllowed &&
                (!requestExactFps || preferAllowedRateIfMissing) && !allowUnlistedFps) {
                int available=0;
                VisitIntervalRates(streamCaps,[&](int rate) {
                    if (range.Contains(rate) && (!available ||
                        (rate<=wantedFps && (available>wantedFps || rate>available)) ||
                        (rate>wantedFps && rate<available))) available=rate;
                });
                if (available && SetVideoFrameDuration(candidate,FrameDurationForRate(available)))
                    fps=available;
            }
            if (range.Contains(fps)) {
                candidates.push_back({candidate, fps, bytes, format});
                continue;
            }
        }
        DeleteMediaType(candidate);
    }

    if (candidates.empty()) {
        SafeRelease(config);
        return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    }

    // Only an absent preference can fall back. An advertised rate that the
    // driver rejects (or a deliberate unlisted request) still fails exactly.
    const bool useAvailableRate = preferAllowedRateIfMissing && requestExactFps && !allowUnlistedFps &&
        std::none_of(candidates.begin(), candidates.end(), [wantedFps](const FormatCandidate& candidate) {
            return candidate.fps == wantedFps;
        });
    if (useAvailableRate) {
        LogQuery(logCallback, L"preferred-rate-unavailable/fps", wantedFps,
                 HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED));
        requestExactFps = false;
        wantedFps = range.maximum;
    }

    std::stable_sort(
        candidates.begin(), candidates.end(),
        [wantedFps, wantedFormat, useAvailableRate, requestExactFps](const FormatCandidate& a,
                                                  const FormatCandidate& b) {
            // A supported exact-rate format wins over an unlisted timing probe
            // in another format. Auto's normal format/fallback order is intact.
            if (a.unlistedProbe != b.unlistedProbe)
                return !a.unlistedProbe;
            if (useAvailableRate && a.fps != b.fps)
                return a.fps > b.fps;
            // Apply the same ordering within and across formats. Above 60
            // keep NV12 priority instead of trading bandwidth for more FPS.
            if (!requestExactFps && wantedFormat == VideoPixelFormat::Auto) {
                // Keep UYVY/HDYC as a fallback: switching to it just for
                // speed would disable recording on a previously working setup.
                if ((a.format == VideoPixelFormat::Uyvy) != (b.format == VideoPixelFormat::Uyvy))
                    return b.format == VideoPixelFormat::Uyvy;
                const int target = (std::min)(60, wantedFps);
                const int aRate = (std::min)(a.fps, target);
                const int bRate = (std::min)(b.fps, target);
                if (aRate != bRate) return aRate > bRate;
            }
            if (wantedFormat == VideoPixelFormat::Auto &&
                a.format != b.format) {
                return PixelFormatRank(a.format) < PixelFormatRank(b.format);
            }
            if (a.fps == wantedFps || b.fps == wantedFps) {
                return a.fps == wantedFps && b.fps != wantedFps;
            }
            const bool aWithin = a.fps < wantedFps;
            const bool bWithin = b.fps < wantedFps;
            if (aWithin != bWithin) return aWithin;
            return aWithin ? a.fps > b.fps : a.fps < b.fps;
        });

    hr = HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    FormatCandidate* selected = nullptr;
    bool requestedRateAdvertised = false;
    for (const auto& candidate : candidates)
        requestedRateAdvertised |= candidate.fps == wantedFps && !candidate.unlistedProbe;
    if (!requestedRateAdvertised) LogQuery(logCallback, L"requested-rate-not-advertised", wantedFps,
                                          HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED));
    for (auto& candidate : candidates) {
        // An explicit selection must never substitute another rate. Unlisted
        // requests are separate and must not contaminate advertised caps.
        if (requestExactFps && candidate.fps != wantedFps) continue;
        DWORD candidateBytes = 0;
        UINT32 candidateStride = 0;
        int candidateFps = candidate.fps;
        if (driverRejectedFormat) *driverRejectedFormat = false;
        hr = ValidateVideoLayout(candidate.mediaType, wantedWidth, wantedHeight,
            candidate.format, candidateBytes, candidateStride, candidateFps, logCallback);
        if (FAILED(hr)) {
            LogQuery(logCallback, L"invalid-candidate-layout/fps", candidate.fps, hr);
            continue;
        }
        hr = config->SetFormat(candidate.mediaType);
        if (driverRejectedFormat) *driverRejectedFormat = FAILED(hr);
        LogQuery(logCallback, L"SetFormat/fps", candidate.fps, hr);
        bool candidateColorMatchesReadback = true;
        if (SUCCEEDED(hr) && requestExactFps) {
            AM_MEDIA_TYPE* actual = nullptr;
            hr = config->GetFormat(&actual);
            if (SUCCEEDED(hr)) {
                hr = IsRequestedFrameRate(actual, wantedFps)
                    ? ValidateVideoLayout(actual, wantedWidth, wantedHeight,
                        candidate.format, candidateBytes, candidateStride, candidateFps, logCallback)
                    : kRequestedFrameRateMismatch;
                // A driver may substitute the other packed-422 subtype.
                // Its byte layout still matches, but candidate-only color
                // hints must not cross that alias boundary.
                if (SUCCEEDED(hr) && candidate.format == VideoPixelFormat::Uyvy)
                    candidateColorMatchesReadback =
                        actual->subtype == candidate.mediaType->subtype;
            }
            DeleteMediaType(actual);
            LogQuery(logCallback, L"exact-fps/readback", wantedFps, hr);
        }
        if (SUCCEEDED(hr)) {
            selected = &candidate;
            imageBytes = candidateBytes;
            stride = candidateStride;
            configuredFps = candidateFps;
            configuredFormat = candidate.format;
            if (acceptedCandidateSubtype)
                *acceptedCandidateSubtype = candidate.mediaType->subtype;
            // Retimed modes may not exist in GetStreamCaps, and GetFormat can
            // omit their color flags. Retain only the accepted candidate's
            // hints; active/connected metadata still takes precedence later.
            if (acceptedCandidateColor && candidateColorMatchesReadback) {
                ExtractDirectShowColorMetadata(
                    candidate.mediaType, *acceptedCandidateColor);
            }
            break;
        }
    }

    if (selected) {
        if (SUCCEEDED(hr) && configuredFps != wantedFps && logCallback) {
            wchar_t message[320]{};
            swprintf_s(
                message,
                L"[video] requested %s %dx%d @ %d unavailable; "
                L"using %d fps at the exact resolution.\n",
                PixelFormatName(configuredFormat), wantedWidth,
                wantedHeight, wantedFps, configuredFps);
            logCallback(message);
        }
    }
    for (auto& candidate : candidates) DeleteMediaType(candidate.mediaType);
    SafeRelease(config);
    return hr;
}

HRESULT GetActiveVideoPinFormat(IPin* videoPin, AM_MEDIA_TYPE** mediaType) {
    if (!videoPin || !mediaType) return E_POINTER;
    *mediaType = nullptr;
    IAMStreamConfig* config = nullptr;
    HRESULT hr = videoPin->QueryInterface(IID_PPV_ARGS(&config));
    if (SUCCEEDED(hr)) hr = config->GetFormat(mediaType);
    if (SUCCEEDED(hr) && !*mediaType) hr = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    SafeRelease(config);
    return hr;
}

std::vector<PixelFormatSupport> ProbePixelFormats(
    IPin* videoPin, int width, int height, HRESULT* queryStatus, LogCallback logCallback,
    VideoCapabilityDiagnostics* diagnostics) {
    std::vector<PixelFormatSupport> result;
    if (queryStatus) *queryStatus = S_OK;
    if (diagnostics) *diagnostics = {};
    if (!videoPin) { if (queryStatus) *queryStatus = E_POINTER; return result; }
    IAMStreamConfig* config = nullptr;
    HRESULT hr = videoPin->QueryInterface(IID_PPV_ARGS(&config));
    int count = 0;
    int capBytes = 0;
    if (SUCCEEDED(hr)) hr = config->GetNumberOfCapabilities(&count, &capBytes);
    if (SUCCEEDED(hr) && ((count > 0 && capBytes < static_cast<int>(sizeof(VIDEO_STREAM_CONFIG_CAPS))) || count < 0))
        hr = E_FAIL;
    if (FAILED(hr)) {
        if (queryStatus) *queryStatus = hr;
        LogQuery(logCallback, L"probe/count", count, hr);
        SafeRelease(config);
        return result;
    }
    std::vector<BYTE> caps(capBytes > 0 ? static_cast<size_t>(capBytes) : 1);
    for (int i = 0; SUCCEEDED(hr) && i < count; ++i) {
        AM_MEDIA_TYPE* mediaType = nullptr;
        const HRESULT entryHr = config->GetStreamCaps(i, &mediaType, caps.data());
        if (FAILED(entryHr) || !mediaType) {
            if (queryStatus) *queryStatus = FAILED(entryHr) ? entryHr : E_FAIL;
            LogQuery(logCallback, L"probe/entry", i, FAILED(entryHr) ? entryHr : E_FAIL);
            LogRejectedMode(logCallback, i, mediaType, L"query-failed");
            DeleteMediaType(mediaType);
            continue;
        }
        VIDEO_STREAM_CONFIG_CAPS streamCaps{};
        if (capBytes >= static_cast<int>(sizeof(streamCaps))) {
            std::memcpy(&streamCaps, caps.data(), sizeof(streamCaps));
        }
        int candidateWidth = 0;
        int candidateHeight = 0;
        REFERENCE_TIME duration = 0;
        DWORD bytes = 0;
        bool candidateTopDown = true;
        const VideoPixelFormat format = PixelFormatFromSubtype(mediaType->subtype);
        const bool knownVideoType = mediaType->majortype == MEDIATYPE_Video &&
            format != VideoPixelFormat::Auto;
        const bool readableHeader = ReadVideoHeader(mediaType, candidateWidth, candidateHeight, duration, bytes, candidateTopDown);
        if (diagnostics && readableHeader && candidateWidth == width && candidateHeight == height) {
            ++diagnostics->matchingResolutionTypes;
            if (!knownVideoType) {
                ++diagnostics->unsupportedMatchingTypes;
                const auto name = SubtypeName(mediaType->subtype);
                auto& names = diagnostics->unsupportedFormatNames;
                if (std::find(names.begin(), names.end(), name) == names.end()) names.push_back(name);
            }
        }
        if (!knownVideoType) {
            LogRejectedMode(logCallback, i, mediaType,
                mediaType->majortype == MEDIATYPE_Video ? L"unsupported-subtype" : L"not-video");
            DeleteMediaType(mediaType);
            continue;
        }
        if (!readableHeader) {
            const HRESULT invalid = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
            if (queryStatus) *queryStatus = invalid;
            LogQuery(logCallback, L"probe/invalid-format", i, invalid);
            LogRejectedMode(logCallback, i, mediaType, L"invalid-header");
        } else if (candidateWidth == width && candidateHeight == height) {
            LogMode(logCallback, i, format, candidateWidth, candidateHeight, duration, streamCaps);
            const int fps = duration > 0 ? static_cast<int>(
                (10'000'000 + duration / 2) / duration) : 0;
            UINT32 checkedStride = 0;
            // Validate geometry even if only the separate interval range is
            // present. This sentinel is never exposed as an advertised rate.
            int checkedFps = fps > 0 ? fps : 1;
            const bool hasTiming = duration > 0 || (duration == 0 &&
                streamCaps.MinFrameInterval > 0 && streamCaps.MaxFrameInterval > 0);
            const HRESULT layoutHr = hasTiming ? ValidateVideoLayout(mediaType, width, height,
                format, bytes, checkedStride, checkedFps, logCallback) : HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
            if (FAILED(layoutHr)) {
                if (queryStatus) *queryStatus = layoutHr;
                LogQuery(logCallback, L"probe/invalid-layout", i, layoutHr);
                if (!hasTiming) LogRejectedMode(logCallback, i, mediaType, L"missing-timing");
                DeleteMediaType(mediaType);
                continue;
            }
            const bool duplicate = std::any_of(
                result.begin(), result.end(),
                [format, fps](const PixelFormatSupport& support) {
                    return support.format == format &&
                           support.selectedFps == fps;
                });
            if (fps > 0 && !duplicate) result.push_back({format, fps});

            VisitIntervalRates(streamCaps,[&](int rate) {
                const bool duplicateRate = std::any_of(result.begin(), result.end(),
                    [format, rate](const PixelFormatSupport& support) {
                        return support.format == format && support.selectedFps == rate;
                    });
                if (!duplicateRate) result.push_back({format, rate});
            });
        } else LogRejectedMode(logCallback, i, mediaType, L"resolution-mismatch");
        DeleteMediaType(mediaType);
    }
    std::sort(
        result.begin(), result.end(),
        [](const PixelFormatSupport& left,
           const PixelFormatSupport& right) {
            if (left.format != right.format) {
                return PixelFormatRank(left.format) <
                       PixelFormatRank(right.format);
            }
            return left.selectedFps > right.selectedFps;
        });
    SafeRelease(config);
    return result;
}

}  // namespace llcv::video
