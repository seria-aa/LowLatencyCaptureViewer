#pragma once
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <cstdio>

namespace llcv::rife_test {
// Optional, per D3D device only. LLCV owns the sleep mode on this device;
// do not change the driver profile or set a frame limiter.
class RifeClockBoost {
    // NV_SET_SLEEP_MODE_PARAMS_V1 and API IDs from NVIDIA's public
    // nvapi.h / nvapi_interface.h. No NVAPI import or bundled driver DLL.
    struct SleepMode {
        unsigned version;
        unsigned char lowLatency, boost;
        unsigned minimumIntervalUs;
        unsigned char markers, minQueueTime, reserved[30];
    };
    static_assert(sizeof(SleepMode)==44);
    using SetMode=int (__cdecl *)(IUnknown*,SleepMode*);
    struct Driver {
        HMODULE module=LoadLibraryExW(L"nvapi64.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        SetMode set=nullptr;
        using Lifecycle=int (__cdecl *)();
        Lifecycle unload=nullptr;

        Driver() noexcept {
            if(!module)return;
            using Query=void* (__cdecl *)(unsigned);
            auto query=reinterpret_cast<Query>(GetProcAddress(module,"nvapi_QueryInterface"));
            if(!query)return;
            auto init=reinterpret_cast<Lifecycle>(query(0x0150e828));
            if(!init||init()!=0)return;
            unload=reinterpret_cast<Lifecycle>(query(0xd22bdd7e));
            set=reinterpret_cast<SetMode>(query(0xac1ca9e0));
        }
        // The library must outlive all playback devices, including retired jobs.
        ~Driver(){if(unload)unload();}
    };
    static bool Nvidia(ID3D11Device* device) noexcept {
        Microsoft::WRL::ComPtr<IDXGIDevice> dxgi;
        Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
        DXGI_ADAPTER_DESC desc{};
        return SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&dxgi))) &&
            SUCCEEDED(dxgi->GetAdapter(&adapter)) && SUCCEEDED(adapter->GetDesc(&desc)) &&
            desc.VendorId==0x10de;
    }
    ID3D11Device* owner=nullptr; // borrowed from the enclosing VulkanFast
    SetMode set=nullptr;
    bool tried=false,active=false,resetFailed=false;
public:
    RifeClockBoost()=default;
    RifeClockBoost(const RifeClockBoost&)=delete;
    RifeClockBoost& operator=(const RifeClockBoost&)=delete;
    ~RifeClockBoost(){
        resetFailed=false; // one final reset attempt before releasing the device
        Enable(false);
    }

    bool Enable(bool enabled,ID3D11Device* device=nullptr) noexcept {
        if(enabled && !tried){
            tried=true;
            if(device && Nvidia(device)){
                static Driver driver;
                set=driver.set;
                owner=device;
            }
        }
        if(!set||active==enabled||resetFailed)return active;
        SleepMode mode{};
        mode.version=sizeof(mode)|(1u<<16);
        mode.boost=enabled;
        const int result=set(owner,&mode);
        fwprintf(stderr,L"[rife-vulkan] 60 fps clock boost %s: %d\n",enabled?L"on":L"off",result);
        if(result==0)active=enabled;
        else if(enabled)set=nullptr; // unsupported driver: don't retry every frame
        else resetFailed=true;
        return active;
    }
};
} // namespace llcv::rife_test
