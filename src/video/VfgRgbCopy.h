#pragma once
#include <d3d11.h>
#include <dxgi1_4.h>

namespace llcv::video {
// The RGB24 repacker has already produced native RGBA8. Only bypass the
// input processor when it would preserve both the bytes and their geometry.
// The capture's row orientation is applied later, at presentation.
constexpr bool CanCopyVfgRgbInput(const D3D11_TEXTURE2D_DESC& source,
                                  DXGI_COLOR_SPACE_TYPE color, UINT width, UINT height) {
    return source.Format == DXGI_FORMAT_R8G8B8A8_UNORM &&
           color == DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709 &&
           source.Width == width && source.Height == height &&
           source.MipLevels == 1 && source.ArraySize == 1 &&
           source.SampleDesc.Count == 1 && source.SampleDesc.Quality == 0;
}
}
