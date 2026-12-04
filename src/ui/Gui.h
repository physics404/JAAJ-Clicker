#pragma once
#include <windows.h>
#include <d3d11.h>

#include "imgui.h"

namespace gui {
    bool Init(HWND window, ID3D11Device* device, ID3D11DeviceContext* context, float dpiScale, ImFont* boldFont);
    void Shutdown();

    float Render();
    bool  IsDragArea(float x, float y);
}
