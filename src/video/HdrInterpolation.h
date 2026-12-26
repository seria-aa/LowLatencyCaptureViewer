#pragma once
#include <d3d11_4.h>
#include "hdrPackTop.h"
#include "hdrPackLeft.h"
#include <wrl/client.h>

namespace llcv::video {

// Both generators exchange RGBA8. Keep the values PQ-encoded throughout;
// neither a Rec.709 conversion nor an SDR tone map belongs in this path.
// Repack only the midpoint so the original processor, NIS and VSR all see
// the same limited-range P010 format and chroma siting as the capture.
class HdrInterpolation {
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11ShaderResourceView> rgb, sourceY, sourceUV, inputs[2];
    Ptr<ID3D11Texture2D> originalPixels;
    Ptr<ID3D11Fence> complete;
    UINT64 ticket=0;
    Ptr<ID3D11Texture2D> packed;
    Ptr<ID3D11UnorderedAccessView> y, uv;
    Ptr<ID3D11ComputeShader> shader;
    Ptr<ID3D11VideoProcessorEnumerator> owner;
    Ptr<ID3D11VideoProcessorInputView> view;
    UINT width=0, height=0;
    DXGI_COLOR_SPACE_TYPE space=DXGI_COLOR_SPACE_CUSTOM;

    HRESULT Init(ID3D11Device5* device, ID3D11Texture2D* output, DXGI_COLOR_SPACE_TYPE input) {
        D3D11_TEXTURE2D_DESC desc{};
        output->GetDesc(&desc);
        if(desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM || (desc.Width|desc.Height)&1) return E_INVALIDARG;
        width=desc.Width; height=desc.Height;
        HRESULT hr=device->CreateShaderResourceView(output,nullptr,&rgb);
        if(FAILED(hr))return hr;
        desc.Format=DXGI_FORMAT_P010;
        // Capture surfaces need zero bind flags on some video processors.
        // Keep SRV access local to interpolation; never change normal playback.
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=0;
        hr=device->CreateTexture2D(&desc,nullptr,&originalPixels);
        if(FAILED(hr))return hr;
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;
        srv.Texture2D.MipLevels=1;
        srv.Format=DXGI_FORMAT_R16_UNORM;
        hr=device->CreateShaderResourceView(originalPixels.Get(),&srv,&sourceY);
        if(FAILED(hr))return hr;
        srv.Format=DXGI_FORMAT_R16G16_UNORM;
        hr=device->CreateShaderResourceView(originalPixels.Get(),&srv,&sourceUV);
        if(FAILED(hr))return hr;
        desc.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
        hr=device->CreateTexture2D(&desc,nullptr,&packed);
        if(FAILED(hr))return hr;
        D3D11_UNORDERED_ACCESS_VIEW_DESC plane{};
        plane.ViewDimension=D3D11_UAV_DIMENSION_TEXTURE2D;
        plane.Format=DXGI_FORMAT_R16_UNORM;
        hr=device->CreateUnorderedAccessView(packed.Get(),&plane,&y);
        if(FAILED(hr))return hr;
        plane.Format=DXGI_FORMAT_R16G16_UNORM;
        hr=device->CreateUnorderedAccessView(packed.Get(),&plane,&uv);
        if(FAILED(hr))return hr;
        hr=device->CreateFence(0,D3D11_FENCE_FLAG_NONE,IID_PPV_ARGS(&complete));
        if(FAILED(hr))return hr;
        const bool left=input==DXGI_COLOR_SPACE_YCBCR_STUDIO_G2084_LEFT_P2020;
        hr=device->CreateComputeShader(left?hdrPackLeft:hdrPackTop,
            left?sizeof(hdrPackLeft):sizeof(hdrPackTop),nullptr,&shader);
        if(SUCCEEDED(hr))space=input;
        return hr;
    }
public:
    HRESULT Prepare(ID3D11Device5* device, ID3D11VideoContext1* vc,
        ID3D11VideoProcessor* original, ID3D11VideoProcessorEnumerator* enumerator,
        ID3D11VideoProcessor* native, ID3D11Texture2D* output, ID3D11Texture2D* current, UINT slot) {
        if(slot>=2)return E_INVALIDARG;
        DXGI_COLOR_SPACE_TYPE input{};
        vc->VideoProcessorGetStreamColorSpace1(original,0,&input);
        if(input!=DXGI_COLOR_SPACE_YCBCR_STUDIO_G2084_TOPLEFT_P2020 &&
           input!=DXGI_COLOR_SPACE_YCBCR_STUDIO_G2084_LEFT_P2020)return DXGI_ERROR_UNSUPPORTED;
        if(space!=input){
            *this=HdrInterpolation{};
            Ptr<ID3D11VideoProcessorEnumerator1> caps;
            HRESULT hr=enumerator->QueryInterface(IID_PPV_ARGS(&caps));
            if(FAILED(hr))return hr;
            BOOL ok=FALSE;
            hr=caps->CheckVideoProcessorFormatConversion(DXGI_FORMAT_P010,input,
                DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020,&ok);
            if(FAILED(hr)||!ok)return DXGI_ERROR_UNSUPPORTED;
            hr=Init(device,output,input);
            if(FAILED(hr))return hr;
        }
        if(!inputs[slot]){
            HRESULT hr=device->CreateShaderResourceView(current,nullptr,&inputs[slot]);
            if(FAILED(hr))return hr;
        }
        vc->VideoProcessorSetStreamColorSpace1(native,0,input);
        vc->VideoProcessorSetOutputColorSpace1(native,DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020);
        return S_OK;
    }

    HRESULT Pack(ID3D11DeviceContext4* ctx, ID3D11VideoDevice* vd, ID3D11Texture2D* source, UINT slot,
        ID3D11VideoProcessorEnumerator* target, ID3D11VideoProcessorInputView*& result) {
        if(slot>=2 || !inputs[slot])return E_INVALIDARG;
        if(owner.Get()!=target || !view){
            D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC desc{};
            desc.ViewDimension=D3D11_VPIV_DIMENSION_TEXTURE2D;
            HRESULT hr=vd->CreateVideoProcessorInputView(packed.Get(),target,&desc,view.ReleaseAndGetAddressOf());
            if(FAILED(hr))return hr;
            owner=target;
        }
        ID3D11UnorderedAccessView* planes[]={y.Get(),uv.Get()};
        ctx->CSSetShader(shader.Get(),nullptr,0);
        ctx->CopyResource(originalPixels.Get(),source);
        ID3D11ShaderResourceView* resources[]={rgb.Get(),inputs[slot].Get(),sourceY.Get(),sourceUV.Get()};
        ctx->CSSetShaderResources(0,4,resources);
        ctx->CSSetUnorderedAccessViews(0,2,planes,nullptr);
        ctx->Dispatch((width+15)/16,(height+15)/16,1);
        ID3D11ShaderResourceView* empty[4]{};
        ID3D11UnorderedAccessView* clear[2]{};
        ctx->CSSetShaderResources(0,4,empty);
        ctx->CSSetUnorderedAccessViews(0,2,clear,nullptr);
        ctx->CSSetShader(nullptr,nullptr,0);
        const HRESULT hr=ctx->Signal(complete.Get(),++ticket);
        if(FAILED(hr))return hr;
        ctx->Flush();
        result=view.Get();
        return S_OK;
    }

    HRESULT Ready() const {
        const auto value=complete->GetCompletedValue();
        if(value==UINT64_MAX)return DXGI_ERROR_DEVICE_REMOVED;
        return value>=ticket?S_OK:S_FALSE;
    }
};
}
