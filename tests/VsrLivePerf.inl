// Live capture timing. Poll without flushing or waiting.
struct VsrLivePerf {
    struct Slot {
        Microsoft::WRL::ComPtr<ID3D11Query> disjoint, begin, end;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> sink;
        bool pending = false, usable = false;
    };
    std::array<Slot, 12> slots{};
    ID3D11Device* device = nullptr;
    Slot* recording = nullptr;
    unsigned sequence = 0, skipped = 0, disjointCount = 0;
    std::vector<double> gpuMs, callbackMs;

    bool InWindow(uint64_t returned) const {
        if (!returned) return false;
        const auto ms = GetTickCount64() - returned;
        // Exclude the transition and the one readback used to verify VSR.
        return (ms >= 550 && ms < 1400) || (ms >= 1800 && ms < 5800);
    }

    void Poll(DirectD3D11Renderer& renderer) {
        for (auto& s : slots) {
            if (!s.pending) continue;
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT interval{};
            auto read = [&](ID3D11Query* q, auto& value) {
                return renderer.context->GetData(q,&value,sizeof(value),D3D11_ASYNC_GETDATA_DONOTFLUSH);
            };
            if (read(s.disjoint.Get(),interval) != S_OK) continue;
            if (!interval.Disjoint && interval.Frequency && s.usable) {
                UINT64 a = 0, b = 0;
                if (read(s.begin.Get(),a) != S_OK || read(s.end.Get(),b) != S_OK) continue;
                if (b >= a) gpuMs.push_back(double(b-a)*1000.0/double(interval.Frequency));
            } else if (s.usable) {
                ++disjointCount;
            }
            s.pending = false;
        }
    }

    void Start(DirectD3D11Renderer& renderer, uint64_t returned) {
        if (device != renderer.device) {
            device = renderer.device;
            slots = {};
            recording = nullptr;
        }
        if (recording) Finish(renderer,false);
        Poll(renderer);
        if (!InWindow(returned) || (++sequence % 4)) return;
        auto it = std::find_if(slots.begin(),slots.end(),[](const Slot& s){return !s.pending;});
        if (it == slots.end()) {++skipped; return;}
        auto& s = *it;
        if (!s.sink) {
            const D3D11_QUERY_DESC stamps{D3D11_QUERY_TIMESTAMP,0};
            const D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT,0};
            Check(device->CreateQuery(&stamps,&s.begin),"live GPU timestamp start");
            Check(device->CreateQuery(&stamps,&s.end),"live GPU timestamp end");
            Check(device->CreateQuery(&disjoint,&s.disjoint),"live GPU timestamp frequency");
            D3D11_TEXTURE2D_DESC d{};
            d.Width=d.Height=d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
            d.Format=renderer.backBufferFormat;
            Check(device->CreateTexture2D(&d,nullptr,&s.sink),"live GPU dependency pixel");
        }
        renderer.context->Begin(s.disjoint.Get());
        renderer.context->End(s.begin.Get());
        recording = &s;
    }

    void Finish(DirectD3D11Renderer& renderer, bool rendered = true) {
        if (!recording) return;
        auto& s = *recording;
        recording = nullptr;
        if (rendered) {
            const UINT x=renderer.outputWidth/2,y=renderer.outputHeight/2;
            const D3D11_BOX center{x,y,0,x+1,y+1,1};
            // Depend on actual output, including work on the video engine.
            renderer.context->CopySubresourceRegion(s.sink.Get(),0,0,0,0,renderer.backBuffer,0,&center);
        }
        renderer.context->End(s.end.Get());
        renderer.context->End(s.disjoint.Get());
        s.usable = rendered;
        s.pending = true;
    }

    void Log(std::ostream& stream) {
        auto print = [&](const char* label,std::vector<double>& data) {
            std::sort(data.begin(),data.end());
            stream << ' ' << label << "_n=" << data.size();
            if (data.empty()) return;
            const auto at = [&](double p){return data[static_cast<size_t>(p*double(data.size()-1))];};
            stream << ' ' << label << "_p50=" << at(.50)
                   << ' ' << label << "_p95=" << at(.95) << ' ' << label << "_p99=" << at(.99);
        };
        stream << "perf";
        print("gpu_upload_to_picture_ms",gpuMs);
        print("callback_to_present_ms",callbackMs);
        stream << " skipped=" << skipped << " disjoint=" << disjointCount << '\n';
        stream.flush();
    }
} g_vsrLivePerf;
