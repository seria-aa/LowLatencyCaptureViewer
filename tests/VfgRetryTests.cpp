#include "video/RifeHalfTest.h"
#include "video/VfgRuntimeInstall.h"
#include <cstdio>
#include <filesystem>

int main() {
    using namespace llcv::rife_test;
    wchar_t path[32768]{};
    auto length=GetModuleFileNameW(nullptr,path,ARRAYSIZE(path));
    if(!length || length>=ARRAYSIZE(path) || !llcv::vfg_runtime::VerifiedDirectory().empty() ||
       std::filesystem::exists(std::filesystem::path(path).parent_path()/L"vfg"/L"NVVideoEffects.dll")) return 1;
    // The first missing DLL stops the real Submit path before any D3D/CUDA call.
    // No files, downloads or actual device failures are needed.
    Half renderer;
    int64_t arrival=1;
    auto submit=[&]{
        return !renderer.Submit(nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,
                                1920,1080,60,arrival++) && status.load()==Status::Failed;
    };
    constexpr auto missing=L"NVVideoEffects.dll";
    constexpr auto marker=L"latched test failure";
    auto detail=[] {return std::wstring_view(fallbackDetail.load());};
    SelectScale(Scale::VfgMedium);
    EnableComponents(true);
    if(!submit() || detail()!=missing) return 2;
    for(int cycle=0;cycle<2;++cycle){
        // Only a fresh initialization republishes the missing component name.
        fallbackDetail.store(marker);
        Request(true);
        for(int frame=0;frame<120;++frame) if(!submit() || detail()!=marker) return 3;
        Request(false);
        Request(true); // No capture and no Invalidate between toggles.
        if(!submit() || detail()!=missing){
            std::fputs("F7 off/on did not retry the failed VFG renderer\n",stderr);
            return 4;
        }
    }
    std::puts("Two quick F7 off/on cycles retried; unchanged requests stayed latched.");
}
