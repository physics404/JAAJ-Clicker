#include "ui/Theme.h"

#include <windows.h>

#include "resource.h"

namespace {
    constexpr float kBaseFontSize = 13.0f;
    constexpr char  kFallbackFont[] = "C:\\Windows\\Fonts\\segoeui.ttf";

    ImFont* LoadEmbeddedFont(int resourceId) {
        HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
        if (!res) return nullptr;
        HGLOBAL     mem  = LoadResource(nullptr, res);
        const void* data = mem ? LockResource(mem) : nullptr;
        const DWORD size = SizeofResource(nullptr, res);
        if (!data || size == 0) return nullptr;

        ImGuiIO&     io = ImGui::GetIO();
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = false;
        ImFont* font = io.Fonts->AddFontFromMemoryTTF(const_cast<void*>(data), static_cast<int>(size), kBaseFontSize, &cfg);
        if (!font) return nullptr;

        ImFontConfig fallback;
        fallback.MergeMode = true;
        io.Fonts->AddFontFromFileTTF(kFallbackFont, kBaseFontSize, &fallback);
        return font;
    }
}

namespace theme {
    Fonts Apply(float dpiScale) {
        ImGuiStyle& st = ImGui::GetStyle();
        ImGui::StyleColorsDark(&st);

        st.WindowPadding     = ImVec2(8, 6);
        st.FramePadding      = ImVec2(12, 9);
        st.ItemSpacing       = ImVec2(8, 8);
        st.ItemInnerSpacing  = ImVec2(8, 8);
        st.WindowRounding    = 0.0f;
        st.ChildRounding     = 0.0f;
        st.FrameRounding     = 8.0f;
        st.PopupRounding     = 12.0f;
        st.GrabRounding      = 4.0f;
        st.ScrollbarRounding = 4.0f;
        st.ScrollbarSize     = 8.0f;
        st.WindowBorderSize  = 0.0f;
        st.ChildBorderSize   = 0.0f;
        st.PopupBorderSize   = 1.0f;
        st.FrameBorderSize   = 1.0f;
        st.DisabledAlpha     = 0.4f;

        ImVec4* c = st.Colors;
        c[ImGuiCol_Text]                 = kText;
        c[ImGuiCol_TextDisabled]         = kTextMuted;
        c[ImGuiCol_WindowBg]             = kPage;
        c[ImGuiCol_ChildBg]              = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_PopupBg]              = kRaised;
        c[ImGuiCol_Border]               = Line(kLineStrong);
        c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_FrameBg]              = kPage;
        c[ImGuiCol_FrameBgHovered]       = kPage;
        c[ImGuiCol_FrameBgActive]        = kPage;
        c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab]        = Line(0.10f);
        c[ImGuiCol_ScrollbarGrabHovered] = Line(0.16f);
        c[ImGuiCol_ScrollbarGrabActive]  = Line(0.22f);
        c[ImGuiCol_TextSelectedBg]       = Alpha(kAccent, 0.35f);
        c[ImGuiCol_ModalWindowDimBg]     = Alpha(kDeep, 0.72f);
        c[ImGuiCol_NavCursor]            = kAccent;
        c[ImGuiCol_InputTextCursor]      = kText;
        c[ImGuiCol_Separator]            = Line(kLine);
        c[ImGuiCol_Button]               = kRaised;
        c[ImGuiCol_ButtonHovered]        = kRaisedHover;
        c[ImGuiCol_ButtonActive]         = kRaisedHover;

        st.ScaleAllSizes(dpiScale);
        st.FontScaleDpi = dpiScale;
        st.FontSizeBase = kBaseFontSize * kFontEm;

        Fonts fonts;
        fonts.medium   = LoadEmbeddedFont(IDR_FONT_MEDIUM);
        fonts.semibold = LoadEmbeddedFont(IDR_FONT_SEMIBOLD);
        if (!fonts.medium) fonts.medium = ImGui::GetIO().Fonts->AddFontDefault();
        if (!fonts.semibold) fonts.semibold = fonts.medium;
        return fonts;
    }
}
