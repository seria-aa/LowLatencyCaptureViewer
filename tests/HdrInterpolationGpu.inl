// Optional hardware check: pass the model directory and, for VFG, its profile.
#include "video/VfgRuntimeInstall.h"
#include <d3d11_4.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <vector>

static int CheckHdrInterpolation(const char* models,const char* profile,bool left,UINT w,int fps) {
    using Microsoft::WRL::ComPtr;
    const UINT h=w*9/16;
    if((w!=1920&&w!=2560&&w!=3840)||(fps!=30&&fps!=60))return 9;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11VideoDevice> vd;
    ComPtr<ID3D11VideoContext1> vc;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_VIDEO_SUPPORT,
        nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&ctx))||FAILED(device.As(&vd))||FAILED(ctx.As(&vc)))return 10;
    D3D11_VIDEO_PROCESSOR_CONTENT_DESC desc{};
    desc.InputWidth=desc.OutputWidth=w;
    desc.InputHeight=desc.OutputHeight=h;
    desc.InputFrameRate=desc.OutputFrameRate={UINT(fps),1};
    ComPtr<ID3D11VideoProcessorEnumerator> owner;
    ComPtr<ID3D11VideoProcessor> processor;
    if(FAILED(vd->CreateVideoProcessorEnumerator(&desc,&owner))||
       FAILED(vd->CreateVideoProcessor(owner.Get(),0,&processor)))return 11;
    vc->VideoProcessorSetStreamColorSpace1(processor.Get(),0,left?
        DXGI_COLOR_SPACE_YCBCR_STUDIO_G2084_LEFT_P2020:DXGI_COLOR_SPACE_YCBCR_STUDIO_G2084_TOPLEFT_P2020);
    vc->VideoProcessorSetOutputColorSpace1(processor.Get(),DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020);
    D3D11_TEXTURE2D_DESC tex{w,h,1,1,DXGI_FORMAT_P010,{1,0},D3D11_USAGE_DEFAULT,0};
    ComPtr<ID3D11Texture2D> source,read,target;
    D3D11_TEXTURE2D_DESC rgb=tex;
    rgb.Format=DXGI_FORMAT_R10G10B10A2_UNORM;
    rgb.BindFlags=D3D11_BIND_RENDER_TARGET;
    D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC out{};
    out.ViewDimension=D3D11_VPOV_DIMENSION_TEXTURE2D;
    ComPtr<ID3D11VideoProcessorOutputView> output;
    if(FAILED(device->CreateTexture2D(&rgb,nullptr,&target)) ||
       FAILED(vd->CreateVideoProcessorOutputView(target.Get(),owner.Get(),&out,&output)))return 20;
    if(FAILED(device->CreateTexture2D(&tex,nullptr,&source)))return 12;
    tex.Usage=D3D11_USAGE_STAGING;tex.BindFlags=0;tex.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(device->CreateTexture2D(&tex,nullptr,&read)))return 13;
    std::vector<unsigned short> pixels(w*h*3/2);
    constexpr int bars[][3]={{64,512,512},{200,512,512},{512,512,512},{720,512,512},
        {940,512,512},{500,390,650},{480,610,395},{600,430,410}};
    for(UINT i=0;i<h*3/2;++i)for(UINT j=0;j<w;++j)
        pixels[i*w+j]=bars[j/(w/8)][i<h?0:1+j%2]<<6;
    // Static 10-bit neutral ramp, isoluminant vertical chroma stripes, and broad patches.
    for (UINT i=300;i<660;++i) for(UINT j=0;j<w;++j){
        pixels[i*w+j]=(i<400 ? 64+(j*877/w) : 512)<<6;
        const int sign=(j/(i<500?2:i<560?8:64))%2 ? 1:-1;
        pixels[(h+i/2)*w+j]=(i<400 ? 512:512+sign*(j%2?128:-128))<<6;
    }
    D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC id{};id.ViewDimension=D3D11_VPIV_DIMENSION_TEXTURE2D;
    ComPtr<ID3D11VideoProcessorInputView> orig;
    if(FAILED(vd->CreateVideoProcessorInputView(source.Get(),owner.Get(),&id,&orig)))return 22;
    rgb.Usage=D3D11_USAGE_STAGING;rgb.BindFlags=0;rgb.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> rb;
    if(FAILED(device->CreateTexture2D(&rgb,nullptr,&rb)))return 23;
    vc->VideoProcessorSetStreamAutoProcessingMode(processor.Get(),0,FALSE);
    auto display=[&](auto* surface, std::vector<UINT>& data){
        D3D11_VIDEO_PROCESSOR_STREAM s{}; s.Enable=TRUE;s.pInputSurface=surface;
        if(FAILED(vc->VideoProcessorBlt(processor.Get(),output.Get(),0,1,&s)))return false;
        ctx->CopyResource(rb.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(ctx->Map(rb.Get(),0,D3D11_MAP_READ,0,&m)))return false;
        for(int row:{350,450,520,600}) {
            auto p=(const UINT*)((const char*)m.pData+row*m.RowPitch);
            data.insert(data.end(),p,p+w);
        }
        ctx->Unmap(rb.Get(),0);
        return true;
    };
    std::vector<UINT> original;
    if(profile){
        // The DLL loader requires an absolute directory, just as in the app.
        llcv::vfg_runtime::Initialize(std::filesystem::absolute(profile));
        for(int i=0;i<500&&llcv::vfg_runtime::InProgress(llcv::vfg_runtime::GetStatus().stage);++i)Sleep(20);
        if(llcv::vfg_runtime::GetStatus().stage!=llcv::vfg_runtime::Stage::Ready)return 14;
    }
    vulkanModelDirectory=std::filesystem::absolute(models).wstring();
    vulkanHud=vulkanHudChroma=true;
    EnableComponents(true);
    SelectScale(profile?Scale::VfgLow:Scale::Fast);
    Half half;
    int seen=0,worst=0;
    bool moved=false;
    using Clock=std::chrono::steady_clock;
    auto next=Clock::now();
    int gaps=0;
    for(int n=0;n<400&&seen<6;++n){
        // Do not add the generation and GPU readback time to the source period.
        while(Clock::now()<next) {
            if(next-Clock::now()>std::chrono::milliseconds(16))Sleep(1);
            else YieldProcessor();
        }
        if(Clock::now()-next>std::chrono::microseconds(500000/fps))++gaps;
        next=Clock::now()+std::chrono::microseconds(1000000/fps);
        for(UINT i=700;i<800;++i)for(UINT j=400;j<900;++j)
            pixels[i*w+j]=(j>=400+n%40*10&&j<500+n%40*10?800:350)<<6;
        ctx->UpdateSubresource(source.Get(),0,nullptr,pixels.data(),w*2,0);
        if(original.empty()&&!display(orig.Get(),original))return 24;
        auto now=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        auto* view=half.Submit(device.Get(),ctx.Get(),vd.Get(),vc.Get(),processor.Get(),owner.Get(),source.Get(),w,h,fps,now);
        if(status.load()==Status::Failed)return 15;
        if(!view)continue;
        ComPtr<ID3D11Resource> result;
        // Compare displayed 10-bit RGB, not just a few uniform P010 samples.
        std::vector<UINT> mid;
        if(!display(view,mid))return 21;
        for(UINT row=0;row<4;++row){
            double total=0;
            std::array<bool,1024> a{},b{};
            for(UINT x=0;x<w;++x){
                const UINT idx=row*w+x;
                a[original[idx]&1023]=true;
                b[mid[idx]&1023]=true;
                for(int shift:{0,10,20})
                    total+=abs(int((mid[idx]>>shift)&1023)-int((original[idx]>>shift)&1023));
            }
            const auto levels=std::count(b.begin(),b.end(),true);
            const auto baseLevels=std::count(a.begin(),a.end(),true);
            const double mean=total/(3*w);
            if(!seen)printf("row=%u mean=%.2f red levels=%d -> %d\n",row,mean,int(baseLevels),int(levels));
            if(row==0 && (baseLevels<800 || levels*100<baseLevels*95))return 25;
            if(mean>(row==1?18:5))return 26;
        }
        view->GetResource(&result);
        ComPtr<ID3D11Texture2D> image;
        if(FAILED(result.As(&image)))return 16;
        image->GetDesc(&tex);
        if(tex.Format!=DXGI_FORMAT_P010||tex.Width!=w||tex.Height!=h)return 17;
        ctx->CopyResource(read.Get(),result.Get());
        D3D11_MAPPED_SUBRESOURCE map{};
        if(FAILED(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 18;
        for(int x=0;x<8;++x)for(int k=0;k<3;++k){
            auto* row=reinterpret_cast<unsigned short*>(static_cast<unsigned char*>(map.pData)+(k?h+100:200)*map.RowPitch);
            int code=row[(w/8)*x+w/16+(k==2)]>>6;
            if(!seen)printf("%d%s",code,k==2?" | ":" ");
            worst=std::max(worst,abs(code-bars[x][k]));
        }
        // A straight copy of the current frame would also pass the static tests.
        // Check the trailing edge of the moving bar for a position between inputs.
        if(n%40!=0){
            auto* line=reinterpret_cast<const unsigned short*>(static_cast<const BYTE*>(map.pData)+750*map.RowPitch);
            const int x=400+n%40*10;
            int bright=0;
            for(int offset=1;offset<=10;++offset)
                bright+=(line[x-offset]>>6)>575;
            moved|=bright>0 && bright<10;
        }
        ctx->Unmap(read.Get(),0);
        ++seen;
    }
    printf("\ngaps=%d status=%d late=%llu ",gaps,int(status.load()),(unsigned long long)late.load());
    printf("\nmidpoints=%d max error=%d codes\n",seen,worst);
    if(!moved)printf("No intermediate movement detected.\n");
    return seen==6&&worst<=6&&moved?0:19;
}
