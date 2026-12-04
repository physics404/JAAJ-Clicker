#include "ui/Theme.h"

namespace theme {
    ImFont* Apply(float dpiScale) {
        ImGuiStyle& st = ImGui::GetStyle();
        ImGui::StyleColorsDark(&st);

        st.WindowPadding     = ImVec2(16, 14);
        st.FramePadding      = ImVec2(10, 5);
        st.ItemSpacing       = ImVec2(10, 10);
        st.ItemInnerSpacing  = ImVec2(8, 6);
        st.CellPadding       = ImVec2(16, 4);
        st.WindowRounding    = 0.0f;
        st.FrameRounding     = 6.0f;
        st.GrabRounding      = 6.0f;
        st.WindowBorderSize  = 0.0f;
        st.FrameBorderSize   = 0.0f;
        st.DisabledAlpha     = 0.35f;

        ImVec4* c = st.Colors;
        c[ImGuiCol_Text]                 = kText;
        c[ImGuiCol_TextDisabled]         = kTextMuted;
        c[ImGuiCol_WindowBg]             = kBackground;
        c[ImGuiCol_Border]               = kBorder;
        c[ImGuiCol_Separator]            = kBorder;
        c[ImGuiCol_TableBorderLight]     = kBorder;
        c[ImGuiCol_TableBorderStrong]    = kBorder;
        c[ImGuiCol_FrameBg]              = kTrack;
        c[ImGuiCol_FrameBgHovered]       = ImVec4(0.196f, 0.259f, 0.400f, 1.0f);
        c[ImGuiCol_FrameBgActive]        = ImVec4(0.231f, 0.302f, 0.459f, 1.0f);
        c[ImGuiCol_CheckMark]            = kAccent;
        c[ImGuiCol_Button]               = kPanel;
        c[ImGuiCol_ButtonHovered]        = kTrack;
        c[ImGuiCol_ButtonActive]         = kAccentDark;

        st.ScaleAllSizes(dpiScale);
        st.FontScaleDpi = dpiScale;

        ImGuiIO& io = ImGui::GetIO();
        st.FontSizeBase = 15.0f;
        ImFont* regular = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 15.0f);
        if (!regular) io.Fonts->AddFontDefault();
        ImFont* bold = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\seguisb.ttf", 15.0f);
        return bold;
    }
}
