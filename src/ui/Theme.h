#pragma once
#include "imgui.h"

namespace theme {
    inline const ImVec4 kBackground  {0.051f, 0.075f, 0.133f, 1.00f};
    inline const ImVec4 kPanel       {0.086f, 0.122f, 0.208f, 1.00f};
    inline const ImVec4 kBorder      {0.137f, 0.188f, 0.302f, 1.00f};
    inline const ImVec4 kTrack       {0.153f, 0.204f, 0.322f, 1.00f};
    inline const ImVec4 kAccent      {0.231f, 0.655f, 1.000f, 1.00f};
    inline const ImVec4 kAccentDark  {0.051f, 0.227f, 0.620f, 1.00f};
    inline const ImVec4 kText        {0.910f, 0.945f, 1.000f, 1.00f};
    inline const ImVec4 kTextMuted   {0.506f, 0.584f, 0.729f, 1.00f};
    inline const ImVec4 kOn          {0.239f, 0.863f, 0.518f, 1.00f};
    inline const ImVec4 kOff         {1.000f, 0.353f, 0.416f, 1.00f};
    inline const ImVec4 kCloseHover  {0.769f, 0.169f, 0.169f, 1.00f};

    ImFont* Apply(float dpiScale);
}
