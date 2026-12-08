#pragma once

#include "ui/OverlayStyle.h"
#include <d3d11.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>

namespace llcv::overlay_ui {
class FpsBadge {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
public:
    struct Rates {
        int detected=0;
        int submitted=0; // Only populated when the output includes generated frames.
        bool operator==(const Rates&) const = default;
    };
    static constexpr LONG Width=116, Height=34;

private:
    Ptr<ID3D11ShaderResourceView> view_;
    Ptr<ID2D1RenderTarget> target_;
    Ptr<ID2D1SolidColorBrush> background_, text_;
    Ptr<IDWriteTextFormat> format_;
    Rates drawn_{-1,0};
    bool unavailable_=false;

    HRESULT Initialize(ID3D11Device* device,ID2D1Factory* d2d,IDWriteFactory* dwrite,
                       const Fonts& fonts,bool hdr,bool english) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=Width; desc.Height=Height;
        desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        Ptr<ID3D11Texture2D> texture;
        Ptr<IDXGISurface> surface;
        HRESULT hr=device->CreateTexture2D(&desc,nullptr,&texture);
        if(SUCCEEDED(hr))hr=texture.As(&surface);
        if(SUCCEEDED(hr))hr=device->CreateShaderResourceView(texture.Get(),nullptr,&view_);
        if(SUCCEEDED(hr))hr=d2d->CreateDxgiSurfaceRenderTarget(surface.Get(),
            D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_HARDWARE,
                D2D1::PixelFormat(desc.Format,D2D1_ALPHA_MODE_PREMULTIPLIED),96.0f,96.0f),
            &target_);
        if(SUCCEEDED(hr))hr=target_->CreateSolidColorBrush(Background(hdr,0.72f),&background_);
        if(SUCCEEDED(hr))hr=target_->CreateSolidColorBrush(Color(kPalette.kText),&text_);
        if(SUCCEEDED(hr))hr=fonts.CreateFormat(dwrite,DWRITE_FONT_WEIGHT_SEMI_BOLD,16.0f,
                                               english,&format_);
        if(FAILED(hr))return hr;
        format_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        format_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        format_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        return S_OK;
    }
public:
    static int DisplayRate(double fps) {
        return std::isfinite(fps)&&fps>0.0
            ? static_cast<int>(std::lround((std::min)(fps,9999.0))) : 0;
    }
    static Rates DisplayRates(int detectedTenths, double submittedFps, bool generated) {
        const int detected=DisplayRate(detectedTenths / 10.0);
        return {detected, detected && generated ? DisplayRate(submittedFps) : 0};
    }
    static void FormatLabel(wchar_t (&label)[24], Rates rates) {
        if(rates.submitted)swprintf_s(label,L"%d → %d",rates.detected,rates.submitted);
        else if(rates.detected)swprintf_s(label,L"%d FPS",rates.detected);
        else wcscpy_s(label,L"— FPS");
    }
    void Reset(){*this=FpsBadge{};}

    ID3D11ShaderResourceView* Refresh(ID3D11Device* device,ID2D1Factory* d2d,
            IDWriteFactory* dwrite,const Fonts& fonts,bool hdr,bool english,Rates rates) {
        if(unavailable_)return nullptr;
        HRESULT hr=S_OK;
        if(!target_)hr=Initialize(device,d2d,dwrite,fonts,hdr,english);
        if(SUCCEEDED(hr)&&drawn_!=rates){
            wchar_t label[24]{};
            FormatLabel(label,rates);
            const auto bounds=D2D1::RectF(0,0,Width,Height);
            target_->BeginDraw();
            target_->Clear(D2D1::ColorF(0,0.0f));
            target_->FillRoundedRectangle(D2D1::RoundedRect(bounds,8.0f,8.0f),background_.Get());
            target_->DrawText(label,static_cast<UINT32>(wcslen(label)),format_.Get(),bounds,text_.Get());
            hr=target_->EndDraw();
            if(SUCCEEDED(hr))drawn_=rates;
        }
        if(FAILED(hr)){
            // A cosmetic badge must not interrupt normal playback.
            Reset();unavailable_=true;return nullptr;
        }
        return view_.Get();
    }
};

// Render-thread only. Measure successful submissions during one source
// cadence, including originals and midpoints, without using Tab's timer.
class FpsBadgeCadence {
public:
    void Reset() { *this={}; }

    FpsBadge::Rates Prepare(std::uint64_t nowUs, int detectedTenths, int sourceFps,
                            std::uint32_t session, std::uint64_t intent) {
        const auto original=FpsBadge::DisplayRates(detectedTenths,0,false);
        // A fixed 60 fps capture can contain a 30 fps game and still submit
        // 120 frames. That is not 30-to-120 interpolation of unique frames.
        if (sourceFps<=0 || std::abs(detectedTenths-sourceFps*10)>std::max(5,sourceFps/2)) {
            Reset();
            return original;
        }
        if (sourceFps!=sourceFps_ || session!=session_ || intent!=intent_ ||
            (started_ && nowUs-lastPresentUs_>150'000)) {
            Reset();
            sourceFps_=sourceFps;
            session_=session;
            intent_=intent;
        }
        return measured_>0 ? FpsBadge::DisplayRates(sourceFps*10,measured_,true) : original;
    }

    void Presented(std::uint64_t nowUs, bool generated) {
        if (!sourceFps_) return;
        // A blocked Present can outlast the previous segment after Prepare().
        if (!started_ || nowUs-lastPresentUs_>150'000) {
            started_=true;
            startUs_=lastPresentUs_=nowUs;
            count_=0;
            generated_=false;
            measured_=0;
            return;
        }
        lastPresentUs_=nowUs;
        ++count_;
        generated_|=generated;
        const auto elapsed=nowUs-startUs_;
        if (elapsed<500'000) return;
        measured_=generated_ ? count_*1'000'000.0/elapsed : 0;
        startUs_=nowUs;
        count_=0;
        generated_=false;
    }

private:
    int sourceFps_=0;
    std::uint32_t session_=0;
    std::uint64_t intent_=0, startUs_=0, lastPresentUs_=0;
    unsigned count_=0;
    double measured_=0;
    bool started_=false, generated_=false;
};
}
