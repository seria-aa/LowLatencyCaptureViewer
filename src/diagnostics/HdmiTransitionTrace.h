#pragma once

#include "video/DirectShowVideoFormat.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>

namespace llcv::diagnostics {

// Private, opt-in trace. Capture callbacks only write preallocated scalar rows;
// CSV is written after the graph stops. No frames or raw pixels are retained.
class HdmiTransitionTrace {
public:
    explicit HdmiTransitionTrace(video::VideoSampleFormat format) : format_(format) {}

    void Record(IMediaSample& sample, HRESULT mediaTypeStatus, const AM_MEDIA_TYPE* type) {
        const auto arrival = std::chrono::steady_clock::now();
        const auto slot = count_.fetch_add(1, std::memory_order_relaxed);
        if (slot >= rows_.size()) return;
        auto& row = rows_[slot];
        row.arrivalUs = std::chrono::duration_cast<std::chrono::microseconds>(arrival-start_).count();
        row.discontinuity = sample.IsDiscontinuity() == S_OK;
        if (FAILED(sample.GetTime(&row.start100ns, &row.end100ns))) row.start100ns = row.end100ns = -1;
        row.typeStatus = mediaTypeStatus;
        if (type) {
            DWORD bytes = 0;
            video::VideoFormatDetails(type, row.changedWidth, row.changedHeight, row.changedDuration, bytes);
        }
        BYTE* data = nullptr;
        const long bytes = sample.GetActualDataLength();
        if (!type && bytes > 0 && bytes <= sample.GetSize() && SUCCEEDED(sample.GetPointer(&data)) && data)
            Fingerprint(row, data, static_cast<size_t>(bytes));
    }

    bool Write(const std::filesystem::path& path) const {
        std::ofstream out(path);
        if (!out) return false;
        out << "capture_fps,arrival_us,media_start_100ns,media_end_100ns,discontinuity,type_hr,"
               "changed_width,changed_height,changed_duration_100ns,image_hash,min_level,max_level,mean_level\n";
        const size_t n = (std::min)(count_.load(std::memory_order_relaxed), rows_.size());
        for (size_t i=0; i<n; ++i) {
            const auto& row=rows_[i];
            out << format_.fps << ',' << row.arrivalUs << ',' << row.start100ns << ',' << row.end100ns << ','
                << row.discontinuity << ',' << row.typeStatus << ',' << row.changedWidth << ',' << row.changedHeight
                << ',' << row.changedDuration << ',' << row.hash << ',' << row.minLevel << ',' << row.maxLevel
                << ',' << row.meanLevel << '\n';
        }
        out.close();
        return bool(out);
    }

private:
    struct Row {
        int64_t arrivalUs=0;
        REFERENCE_TIME start100ns=-1,end100ns=-1,changedDuration=0;
        int changedWidth=0,changedHeight=0;
        HRESULT typeStatus=S_FALSE;
        bool discontinuity=false;
        uint64_t hash=0;
        int minLevel=-1,maxLevel=-1,meanLevel=-1;
    };

    void Fingerprint(Row& row, const BYTE* data, size_t bytes) const {
        using Format=video::VideoPixelFormat;
        const size_t bpp=format_.format==Format::Rgb24 ? 3 : format_.format==Format::Nv12 ? 1 : 0;
        if (!bpp || format_.width<=0 || format_.height<=0 ||
            size_t(format_.width)*bpp>format_.stride || size_t(format_.height)>bytes/format_.stride)
            return;
        uint64_t hash=14695981039346656037ull;
        int low=255,high=0,total=0;
        for (int y=1;y<=6;++y) for (int x=1;x<=8;++x) {
            const auto* pixel=data+size_t(format_.height*y/7)*format_.stride+size_t(format_.width*x/9)*bpp;
            const int level=bpp==3 ? (int(pixel[0])+pixel[1]+pixel[2])/3 : pixel[0];
            low=(std::min)(level,low);high=(std::max)(level,high);total+=level;
            for(size_t channel=0;channel<bpp;++channel) hash=(hash^pixel[channel])*1099511628211ull;
        }
        row.hash=hash;row.minLevel=low;row.maxLevel=high;row.meanLevel=total/48;
    }

    const video::VideoSampleFormat format_;
    const std::chrono::steady_clock::time_point start_=std::chrono::steady_clock::now();
    std::array<Row,24576> rows_{}; // Three minutes at 120 callbacks/s plus headroom.
    std::atomic<size_t> count_{0};
};

} // namespace llcv::diagnostics
