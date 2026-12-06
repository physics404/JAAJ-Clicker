#pragma once
#include <windows.h>
#include <d3d11.h>

#include "ui/Theme.h"

namespace gui {
    bool Init(HWND window, ID3D11Device* device, ID3D11DeviceContext* context, float dpiScale, const theme::Fonts& fonts);
    void Shutdown();

    void Render();
    bool IsDragArea(float x, float y);
}
