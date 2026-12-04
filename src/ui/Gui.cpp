#include "ui/Gui.h"

#include <windows.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "config/Config.h"
#include "core/GameLink.h"
#include "core/Input.h"
#include "core/Items.h"
#include "core/Profiles.h"
#include "core/State.h"
#include "resource.h"
#include "ui/Theme.h"

#pragma warning(push, 0)
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#pragma warning(pop)

namespace {
    constexpr float kAnimSpeed        = 14.0f;
    constexpr float kCpsAnimSpeed     = 8.0f;
    constexpr float kSavedShowSeconds = 1.2f;
    constexpr float kSavedFadeSeconds = 0.6f;

    HWND                      g_window     = nullptr;
    float                     g_scale      = 1.0f;
    ImFont*                   g_bold       = nullptr;
    ID3D11ShaderResourceView* g_logo       = nullptr;
    float                     g_logoAspect = 1.0f;

    struct Keys {
        int left = 0, right = 0, profile = 0;
        bool operator==(const Keys&) const = default;
        static Keys Current() { return {state::leftKey, state::rightKey, state::profileKey}; }
    };

    Settings g_savedSettings;
    Keys     g_savedKeys;
    uint32_t g_savedRevision = 0;
    double   g_savedAt       = -100.0;

    struct Rect {
        ImVec2 min;
        ImVec2 max;
        bool Contains(float x, float y) const { return x >= min.x && x < max.x && y >= min.y && y < max.y; }
    };

    float             g_headerBottom = 0.0f;
    bool              g_popupOpen    = false;
    std::vector<Rect> g_clickable;

    float g_leftCpsShown  = 0.0f;
    float g_rightCpsShown = 0.0f;

    float S(float v) { return v * g_scale; }

    ImU32 Col(const ImVec4& c, float alpha = 1.0f) {
        return ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, c.w * alpha));
    }

    ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) {
        return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
    }

    ImGuiID AnimKey(ImGuiID id, ImGuiID salt) {
        return id * 31u + salt;
    }

    float Animate(ImGuiID key, float target, float speed = kAnimSpeed) {
        ImGuiStorage* store = ImGui::GetStateStorage();
        float value = store->GetFloat(key, target);
        value += (target - value) * std::min(1.0f, ImGui::GetIO().DeltaTime * speed);
        if (std::fabs(target - value) < 0.002f) value = target;
        store->SetFloat(key, value);
        return value;
    }

    void KeepClickable() {
        g_clickable.push_back({ImGui::GetItemRectMin(), ImGui::GetItemRectMax()});
    }

    bool LoadLogo(ID3D11Device* device, ID3D11DeviceContext* context) {
        HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_LOGO), RT_RCDATA);
        if (!res) return false;
        HGLOBAL mem = LoadResource(nullptr, res);
        const void* data = mem ? LockResource(mem) : nullptr;
        const DWORD size = SizeofResource(nullptr, res);
        if (!data || size == 0) return false;

        int w = 0, h = 0, n = 0;
        stbi_uc* px = stbi_load_from_memory(static_cast<const stbi_uc*>(data), static_cast<int>(size), &w, &h, &n, 4);
        if (!px) return false;

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width            = static_cast<UINT>(w);
        desc.Height           = static_cast<UINT>(h);
        desc.MipLevels        = 0;
        desc.ArraySize        = 1;
        desc.Format           = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage            = D3D11_USAGE_DEFAULT;
        desc.BindFlags        = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        desc.MiscFlags        = D3D11_RESOURCE_MISC_GENERATE_MIPS;

        ID3D11Texture2D* tex = nullptr;
        bool ok = SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &tex));
        if (ok) {
            context->UpdateSubresource(tex, 0, nullptr, px, static_cast<UINT>(w * 4), 0);

            D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
            srv.Format              = desc.Format;
            srv.ViewDimension       = D3D11_SRV_DIMENSION_TEXTURE2D;
            srv.Texture2D.MipLevels = static_cast<UINT>(-1);
            ok = SUCCEEDED(device->CreateShaderResourceView(tex, &srv, &g_logo));
            if (ok) context->GenerateMips(g_logo);
            tex->Release();
        }
        stbi_image_free(px);
        g_logoAspect = static_cast<float>(w) / static_cast<float>(h);
        return ok;
    }

    std::string WithLinkStatus(const char* text) {
        const char* status = "waiting for Minecraft";
        switch (gamelink::GetStatus()) {
        case gamelink::Status::Active:       status = "active"; break;
        case gamelink::Status::Unsupported:  status = "this Minecraft version is not supported"; break;
        case gamelink::Status::InjectFailed: status = "could not load into Minecraft"; break;
        default: break;
        }
        return std::string(text) + "\n\nGame link (1.8.9 vanilla, OptiFine, Forge): " + status;
    }

    enum class Icon { Plus, More, Minimize, Close, Check };

    void DrawIcon(ImDrawList* dl, Icon icon, ImVec2 c, ImU32 color) {
        const float half  = S(5.0f);
        const float thick = S(1.5f);
        switch (icon) {
        case Icon::Plus:
            dl->AddLine(ImVec2(c.x - half, c.y), ImVec2(c.x + half, c.y), color, thick);
            dl->AddLine(ImVec2(c.x, c.y - half), ImVec2(c.x, c.y + half), color, thick);
            break;
        case Icon::More:
            for (int i = -1; i <= 1; ++i)
                dl->AddCircleFilled(ImVec2(c.x + static_cast<float>(i) * S(5.0f), c.y), S(1.7f), color);
            break;
        case Icon::Minimize:
            dl->AddLine(ImVec2(c.x - half, c.y), ImVec2(c.x + half, c.y), color, S(1.0f));
            break;
        case Icon::Close:
            dl->AddLine(ImVec2(c.x - half, c.y - half), ImVec2(c.x + half, c.y + half), color, S(1.0f));
            dl->AddLine(ImVec2(c.x - half, c.y + half), ImVec2(c.x + half, c.y - half), color, S(1.0f));
            break;
        case Icon::Check:
            dl->AddLine(ImVec2(c.x - S(4.0f), c.y), ImVec2(c.x - S(1.0f), c.y + S(3.0f)), color, thick);
            dl->AddLine(ImVec2(c.x - S(1.0f), c.y + S(3.0f)), ImVec2(c.x + S(4.5f), c.y - S(3.5f)), color, thick);
            break;
        }
    }

    bool IconButton(const char* id, Icon icon, const char* tooltip) {
        const float  size    = ImGui::GetFrameHeight();
        const ImVec2 pos     = ImGui::GetCursorScreenPos();
        const bool   clicked = ImGui::InvisibleButton(id, ImVec2(size, size));
        const bool   hovered = ImGui::IsItemHovered();
        const float  hover   = Animate(AnimKey(ImGui::GetItemID(), 1), hovered ? 1.0f : 0.0f);
        KeepClickable();
        if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", tooltip);

        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 end(pos.x + size, pos.y + size);
        dl->AddRectFilled(pos, end, Col(Mix(theme::kPanel, theme::kTrack, hover)), ImGui::GetStyle().FrameRounding);
        dl->AddRect(pos, end, Col(theme::kBorder), ImGui::GetStyle().FrameRounding, 0, S(1.0f));
        DrawIcon(dl, icon, ImVec2(pos.x + size * 0.5f, pos.y + size * 0.5f), Col(Mix(theme::kTextMuted, theme::kText, hover)));
        return clicked;
    }

    bool Toggle(const char* id, bool* value) {
        const float  frameH  = ImGui::GetFrameHeight();
        const float  w       = S(36.0f);
        const float  h       = S(20.0f);
        const ImVec2 pos     = ImGui::GetCursorScreenPos();
        const bool   clicked = ImGui::InvisibleButton(id, ImVec2(w, frameH));
        if (clicked) *value = !*value;

        const ImGuiID key     = ImGui::GetItemID();
        const bool    hovered = ImGui::IsItemHovered();
        const float   on      = Animate(AnimKey(key, 1), *value ? 1.0f : 0.0f);
        const float   hover   = Animate(AnimKey(key, 2), hovered ? 1.0f : 0.0f);
        if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

        const ImVec4 offColor = Mix(theme::kTrack, theme::kTextMuted, 0.18f * hover);
        const ImVec4 onColor  = Mix(theme::kAccent, theme::kText, 0.12f * hover);
        const float  top      = pos.y + (frameH - h) * 0.5f;
        const float  knobR    = h * 0.5f - S(3.0f);
        const float  knobX    = pos.x + h * 0.5f + (w - h) * on;

        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(pos.x, top), ImVec2(pos.x + w, top + h), Col(Mix(offColor, onColor, on)), h * 0.5f);
        dl->AddCircleFilled(ImVec2(knobX, top + h * 0.5f), knobR, Col(theme::kText));
        return clicked;
    }

    struct SliderResult {
        bool changed   = false;
        bool wantsEdit = false;
    };

    SliderResult Slider(const char* id, float* lo, float* hi, float vmin, float vmax, float width) {
        const float  h   = ImGui::GetFrameHeight();
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton(id, ImVec2(width, h));

        const bool  active  = ImGui::IsItemActive();
        const bool  hovered = ImGui::IsItemHovered();
        const float r  = S(7.0f);
        const float x0 = pos.x + r;
        const float x1 = pos.x + width - r;
        const float cy = pos.y + h * 0.5f;

        auto toX = [&](float v) { return x0 + (x1 - x0) * (v - vmin) / (vmax - vmin); };
        auto toV = [&](float x) {
            const float t = std::clamp((x - x0) / (x1 - x0), 0.0f, 1.0f);
            return std::round(vmin + t * (vmax - vmin));
        };

        ImGuiStorage* store = ImGui::GetStateStorage();
        const ImGuiID key   = ImGui::GetItemID();
        const float   mx    = ImGui::GetIO().MousePos.x;
        int grabbed = store->GetInt(key, 0);

        if (ImGui::IsItemActivated()) {
            if (!hi) {
                grabbed = 1;
            } else {
                const float dl = std::fabs(mx - toX(*lo));
                const float dh = std::fabs(mx - toX(*hi));
                grabbed = (*lo == *hi) ? (mx < toX(*lo) ? 1 : 2) : (dl <= dh ? 1 : 2);
            }
        }

        SliderResult result;
        result.wantsEdit = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
        if (active && grabbed && ImGui::GetIO().MouseDelta.x != 0.0f) {
            float v = toV(mx);
            if (grabbed == 1) {
                if (hi) v = std::min(v, *hi);
                if (v != *lo) { *lo = v; result.changed = true; }
            } else {
                v = std::max(v, *lo);
                if (v != *hi) { *hi = v; result.changed = true; }
            }
        }
        if (!active) grabbed = 0;
        store->SetInt(key, grabbed);

        if (hovered || active) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (hovered && !active) ImGui::SetTooltip("Drag to set · Double-click to type a value");

        ImDrawList* dl    = ImGui::GetWindowDrawList();
        const float th    = S(2.0f);
        const float fill0 = hi ? toX(*lo) : x0;
        const float fill1 = hi ? toX(*hi) : toX(*lo);
        const float hover = Animate(AnimKey(key, 1), (hovered || active) ? 1.0f : 0.0f);
        dl->AddRectFilled(ImVec2(x0, cy - th), ImVec2(x1, cy + th), Col(theme::kTrack), th);
        dl->AddRectFilled(ImVec2(fill0, cy - th), ImVec2(fill1, cy + th), Col(theme::kAccent), th);

        auto handle = [&](float v, int which) {
            const float grow = (active && grabbed == which) ? S(1.5f) : S(1.0f) * hover;
            const float rr   = r + grow;
            dl->AddCircleFilled(ImVec2(toX(v), cy), rr, Col(theme::kAccent));
            dl->AddCircleFilled(ImVec2(toX(v), cy), rr - S(2.5f), Col(theme::kText));
        };
        handle(*lo, 1);
        if (hi) handle(*hi, 2);
        return result;
    }

    std::string FormatValue(float value) {
        char        text[16];
        const float whole = std::round(value);
        if (std::fabs(value - whole) < limits::kValueStep * 0.5f)
            std::snprintf(text, sizeof(text), "%d", static_cast<int>(whole));
        else
            std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(value));
        return text;
    }

    enum class ValueKind { Plain, Percent };

    std::string FormatPercent(float value) {
        if (value <= limits::kMinPercent) return "Off";
        if (value >= limits::kMaxPercent) return "Max";
        return FormatValue(value) + "%";
    }

    std::string FormatRange(float lo, const float* hi) {
        if (!hi || *hi == lo) return FormatValue(lo);
        return FormatValue(lo) + "–" + FormatValue(*hi);
    }

    bool EditField(const char* label, const char* id, float* value) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(theme::kTextMuted, "%s", label);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(S(64.0f));
        ImGui::InputFloat(id, value, 0.0f, 0.0f, "%.1f");
        return ImGui::IsItemDeactivatedAfterEdit();
    }

    struct Column {
        float x;
        float w;
        float labelW;
        float valueW;
    };

    Column BeginColumn() {
        Column c;
        c.x      = ImGui::GetCursorPosX();
        c.w      = ImGui::GetContentRegionAvail().x;
        c.labelW = S(74.0f);
        c.valueW = ImGui::CalcTextSize("30.5–30.5").x;
        return c;
    }

    bool Label(const Column& c, const char* text) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(theme::kTextMuted, "%s", text);
        const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
        ImGui::SameLine();
        ImGui::SetCursorPosX(c.x + c.labelW);
        return hovered;
    }

    float RemainingWidth(const Column& c) {
        return c.x + c.w - c.valueW - ImGui::GetStyle().ItemSpacing.x - ImGui::GetCursorPosX();
    }

    void ValueEditor(const Column& c, const char* id, float* lo, float* hi, float vmin, float vmax, ValueKind kind,
                     bool openNow) {
        const std::string text = kind == ValueKind::Percent ? FormatPercent(*lo) : FormatRange(*lo, hi);
        ImGui::SameLine();
        ImGui::SetCursorPosX(c.x + c.w - ImGui::CalcTextSize(text.c_str()).x);
        ImGui::TextUnformatted(text.c_str());
        const bool clicked = ImGui::IsItemClicked();
        if (ImGui::IsItemHovered()) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetTooltip("Click to type a value");
            const ImVec2 a = ImGui::GetItemRectMin();
            const ImVec2 b = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, b.y), b, Col(theme::kAccent), S(1.0f));
        }

        ImGuiStorage* store  = ImGui::GetStateStorage();
        const ImGuiID popup  = ImGui::GetID(id);
        float         editLo = store->GetFloat(popup + 1, *lo);
        float         editHi = store->GetFloat(popup + 2, hi ? *hi : 0.0f);
        if (clicked || openNow) {
            editLo = *lo;
            if (hi) editHi = *hi;
            ImGui::OpenPopup(id);
        }

        if (ImGui::BeginPopup(id)) {
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            bool done = EditField(hi ? "Min" : "Value", "##lo", &editLo);
            if (hi) {
                ImGui::SameLine(0.0f, S(12.0f));
                done = EditField("Max", "##hi", &editHi) || done;
            }
            if (done) {
                editLo = limits::Snap(editLo, vmin, vmax);
                if (hi) {
                    editHi = limits::Snap(editHi, vmin, vmax);
                    if (editHi < editLo) std::swap(editLo, editHi);
                    *hi = editHi;
                }
                *lo = editLo;
                if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))
                    ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        store->SetFloat(popup + 1, editLo);
        store->SetFloat(popup + 2, editHi);
    }

    void RangeRow(const Column& c, const char* label, const char* sliderId, const char* editorId, float* lo, float* hi,
                  float vmin, float vmax, ValueKind kind = ValueKind::Plain) {
        if (label) Label(c, label);
        const SliderResult slider = Slider(sliderId, lo, hi, vmin, vmax, RemainingWidth(c));
        ValueEditor(c, editorId, lo, hi, vmin, vmax, kind, slider.wantsEdit);
    }

    void KeyChip(const char* id, BindTarget target, int vk, const char* action) {
        const bool        binding = state::binding == target;
        const std::string text    = binding ? "Press a key..." : vk ? input::KeyName(vk) : "No key";
        const float       frameH  = ImGui::GetFrameHeight();
        const float       h       = std::round(frameH * 0.8f);
        const ImVec2      ts      = ImGui::CalcTextSize(text.c_str());
        const float       w       = ts.x + S(16.0f);
        const ImVec2      pos     = ImGui::GetCursorScreenPos();

        if (ImGui::InvisibleButton(id, ImVec2(w, frameH)))
            state::binding = binding ? BindTarget::None : target;
        const bool  hovered = ImGui::IsItemHovered();
        const float hover   = Animate(AnimKey(ImGui::GetItemID(), 1), hovered ? 1.0f : 0.0f);
        KeepClickable();
        if (hovered) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (!binding) ImGui::SetTooltip("%s\nClick, then press a key\nEsc: cancel · Delete: none", action);
        }

        ImDrawList*  dl  = ImGui::GetWindowDrawList();
        const ImVec2 min(pos.x, pos.y + (frameH - h) * 0.5f);
        const ImVec2 max(pos.x + w, min.y + h);
        const float  round = S(5.0f);
        dl->AddRectFilled(min, max, Col(binding ? theme::kAccentDark : Mix(theme::kPanel, theme::kTrack, hover)), round);
        dl->AddRect(min, max, Col(binding ? theme::kAccent : Mix(theme::kBorder, theme::kAccent, 0.6f * hover)), round, 0, S(1.0f));
        dl->AddText(ImVec2(min.x + (w - ts.x) * 0.5f, min.y + (h - ts.y) * 0.5f),
                    Col((vk || binding) ? theme::kText : theme::kTextMuted), text.c_str());
    }

    void ColumnTitle(const Column& c, const char* title, const char* toggleId, bool* enabled, const char* keyId,
                     BindTarget target, int vk, float measuredCps, float& shownCps) {
        const float on = Animate(AnimKey(ImGui::GetID(toggleId), 7), *enabled ? 1.0f : 0.0f);
        ImGui::AlignTextToFramePadding();
        if (g_bold) ImGui::PushFont(g_bold, 0.0f);
        ImGui::TextColored(Mix(theme::kTextMuted, theme::kAccent, on), "%s", title);
        if (g_bold) ImGui::PopFont();
        ImGui::SameLine(0.0f, S(10.0f));
        KeyChip(keyId, target, vk, "Key that turns this column on / off");

        shownCps += (measuredCps - shownCps) * std::min(1.0f, ImGui::GetIO().DeltaTime * kCpsAnimSpeed);
        if (std::fabs(measuredCps - shownCps) < 0.05f) shownCps = measuredCps;

        const float toggleX = c.x + c.w - S(36.0f);
        if (state::binding != target) {
            char cps[24];
            std::snprintf(cps, sizeof(cps), "%.1f CPS", static_cast<double>(shownCps));
            ImGui::SameLine();
            ImGui::SetCursorPosX(toggleX - ImGui::GetStyle().ItemSpacing.x - ImGui::CalcTextSize(cps).x);
            ImGui::TextColored(Mix(theme::kTextMuted, theme::kOn, std::clamp(shownCps, 0.0f, 1.0f)), "%s", cps);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Real clicks sent during the last second");
        }

        ImGui::SameLine();
        ImGui::SetCursorPosX(toggleX);
        Toggle(toggleId, enabled);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", *enabled ? "Column on" : "Column off");
    }

    void ItemButtons(const Column& c, const char* id, std::span<const items::CategoryInfo> categories, uint8_t& mask) {
        const int   n   = static_cast<int>(categories.size());
        const float gap = S(6.0f);
        const float h   = ImGui::GetFrameHeight();
        const float w   = (c.w - gap * static_cast<float>(n - 1)) / static_cast<float>(n);
        ImDrawList* dl  = ImGui::GetWindowDrawList();

        ImGui::PushID(id);
        for (int i = 0; i < n; ++i) {
            if (i) ImGui::SameLine(0.0f, gap);
            ImGui::PushID(i);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##item", ImVec2(w, h)))
                mask = static_cast<uint8_t>(mask ^ (1u << i));
            const bool    hovered = ImGui::IsItemHovered();
            const ImGuiID key     = ImGui::GetItemID();
            const float   on      = Animate(AnimKey(key, 1), ((mask >> i) & 1) ? 1.0f : 0.0f);
            const float   hover   = Animate(AnimKey(key, 2), hovered ? 1.0f : 0.0f);
            if (hovered) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ImGui::SetTooltip("%s", categories[i].description);
            }

            const ImVec2 q(p.x + w, p.y + h);
            const float  round = S(5.0f);
            const ImVec4 offBg = Mix(theme::kTrack, theme::kBorder, 0.4f * (1.0f - hover));
            dl->AddRectFilled(p, q, Col(Mix(offBg, theme::kAccentDark, on)), round);
            dl->AddRect(p, q, Col(theme::kAccent, on), round, 0, S(1.5f));

            const char*  label = categories[i].label;
            const ImVec2 ts    = ImGui::CalcTextSize(label);
            dl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f),
                        Col(Mix(Mix(theme::kTextMuted, theme::kText, 0.5f * hover), theme::kText, on)), label);
            ImGui::PopID();
        }
        ImGui::PopID();
    }

    void ItemsRow(const Column& c, const char* id, std::span<const items::CategoryInfo> categories, uint8_t& mask,
                  const char* tooltip) {
        const bool  labelHovered = Label(c, "Items");
        const bool  any          = mask == 0;
        const char* status       = any ? "Any item" : "Selected items only";
        ImGui::SetCursorPosX(c.x + c.w - ImGui::CalcTextSize(status).x);
        ImGui::TextColored(any ? theme::kTextMuted : theme::kAccent, "%s", status);
        if (labelHovered || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", WithLinkStatus(tooltip).c_str());
        ItemButtons(c, id, categories, mask);
    }

    void ToggleRow(const Column& c, const char* label, const char* id, bool* value, const std::string& tooltip) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(theme::kTextMuted, "%s", label);
        const bool labelHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
        ImGui::SameLine();
        ImGui::SetCursorPosX(c.x + c.w - S(36.0f));
        Toggle(id, value);
        if (labelHovered || ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip.c_str());
    }

    void SwitchedRangeRow(const Column& c, const char* label, const char* toggleId, bool* on, const char* tooltip,
                          const char* sliderId, const char* editorId, float* lo, float* hi, float vmin, float vmax,
                          ValueKind kind) {
        const bool labelHovered = Label(c, label);
        Toggle(toggleId, on);
        if (labelHovered || ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip);
        ImGui::SameLine(0.0f, S(14.0f));
        ImGui::BeginDisabled(!*on);
        RangeRow(c, nullptr, sliderId, editorId, lo, hi, vmin, vmax, kind);
        ImGui::EndDisabled();
    }

    void LabeledRangeRow(const Column& c, const char* label, const char* tooltip, const char* sliderId,
                         const char* editorId, float* lo, float* hi, float vmin, float vmax, ValueKind kind) {
        const bool labelHovered = Label(c, label);
        RangeRow(c, nullptr, sliderId, editorId, lo, hi, vmin, vmax, kind);
        if (labelHovered) ImGui::SetTooltip("%s", tooltip);
    }

    constexpr char kHumanizeTip[] =
        "How alive the rhythm feels\n"
        "Off: smooth and steady · Max: waves and small irregularities\n"
        "Clicks never get slower than your min CPS";
    constexpr char kSpikesTip[] =
        "Short bursts above your max CPS, like a player speeding up\n"
        "The slider sets how often they happen, how high and how long";

    void LeftColumn(Settings& s) {
        const Column c = BeginColumn();
        ColumnTitle(c, "LEFT CLICK", "##left", &s.leftEnabled, "##leftkey", BindTarget::Left, state::leftKey,
                    state::leftMeasuredCps, g_leftCpsShown);

        ImGui::BeginDisabled(!s.leftEnabled);
        RangeRow(c, "CPS", "##leftcps", "leftcpsedit", &s.leftMinCps, &s.leftMaxCps, limits::kMinCps, limits::kMaxCps);
        LabeledRangeRow(c, "Humanize", kHumanizeTip, "##lefthumanize", "lefthumanizeedit", &s.leftHumanize, nullptr,
                        limits::kMinPercent, limits::kMaxPercent, ValueKind::Percent);
        SwitchedRangeRow(c, "Spikes", "##leftspikes", &s.leftSpikes, kSpikesTip, "##leftspikestrength",
                         "leftspikeedit", &s.leftSpikeStrength, nullptr, limits::kMinPercent, limits::kMaxPercent,
                         ValueKind::Percent);
        SwitchedRangeRow(c, "Jitter", "##jitter", &s.jitter,
                         "Small aim movements while clicking\nThe slider sets the strength (pixels)",
                         "##jitterstrength", "jitteredit", &s.jitterStrength, nullptr, limits::kMinJitter,
                         limits::kMaxJitter, ValueKind::Plain);

        const std::string inventoryTip = WithLinkStatus("Keep clicking in inventories and containers (chest, furnace...)\n"
                                                        "with its own CPS, never in the chat or the pause menu");
        SwitchedRangeRow(c, "Inventory", "##inventory", &s.inventory, inventoryTip.c_str(), "##inventorycps",
                         "inventorycpsedit", &s.inventoryMinCps, &s.inventoryMaxCps, limits::kMinCps, limits::kMaxCps,
                         ValueKind::Plain);

        ToggleRow(c, "Allow Breaking Blocks", "##breakblocks", &s.allowBreakingBlocks,
                  WithLinkStatus("Holds the click instead of spamming while you aim at a block\n"
                                 "Clicking resumes as soon as you aim at a player or the air"));

        ItemsRow(c, "leftitembuttons", items::kLeftCategories, s.leftItemMask,
                 "Left click only works in game while you hold a selected item\n"
                 "Nothing selected: any item works\nInventories are not filtered");
        ImGui::EndDisabled();
    }

    void RightColumn(Settings& s) {
        const Column c = BeginColumn();
        ColumnTitle(c, "RIGHT CLICK", "##right", &s.rightEnabled, "##rightkey", BindTarget::Right, state::rightKey,
                    state::rightMeasuredCps, g_rightCpsShown);

        ImGui::BeginDisabled(!s.rightEnabled);
        RangeRow(c, "CPS", "##rightcps", "rightcpsedit", &s.rightMinCps, &s.rightMaxCps, limits::kMinCps, limits::kMaxCps);
        LabeledRangeRow(c, "Humanize", kHumanizeTip, "##righthumanize", "righthumanizeedit", &s.rightHumanize, nullptr,
                        limits::kMinPercent, limits::kMaxPercent, ValueKind::Percent);
        LabeledRangeRow(c, "Rod",
                        "CPS used while you hold a fishing rod\n"
                        "Keep it low: the rod needs time to reach the target before it is pulled back",
                        "##rodcps", "rodcpsedit", &s.rodMinCps, &s.rodMaxCps, limits::kMinCps, limits::kMaxCps,
                        ValueKind::Plain);
        ItemsRow(c, "rightitembuttons", items::kRightCategories, s.rightItemMask,
                 "Right click only works while you hold a selected item\n"
                 "Nothing selected: any item works\n"
                 "Bows, food, potions, buckets and ender pearls are never spammed");
        ImGui::EndDisabled();
    }

    struct LinkInfo {
        const char* label;
        ImVec4      color;
        const char* detail;
    };

    LinkInfo DescribeLink(gamelink::Status status) {
        switch (status) {
        case gamelink::Status::Active:
            return {"Game linked", theme::kOn, "Connected to Minecraft"};
        case gamelink::Status::Waiting:
            return {"Waiting for Minecraft", theme::kTextMuted, "Start Minecraft 1.8.9 (vanilla, OptiFine or Forge)"};
        case gamelink::Status::Unsupported:
            return {"Client not supported", theme::kOff, "This Minecraft version or client is not supported"};
        case gamelink::Status::InjectFailed:
            return {"Link failed", theme::kOff, "Could not load into Minecraft (64-bit Java only)"};
        default:
            return {"Link unavailable", theme::kOff, "The game link could not start"};
        }
    }

    void LinkIndicator(float rightEdge) {
        const gamelink::Status status = gamelink::GetStatus();
        const LinkInfo info  = DescribeLink(status);
        const float    textW = ImGui::CalcTextSize(info.label).x;
        const float    dotR  = S(4.0f);
        ImGui::SetCursorPosX(rightEdge - textW);
        ImGui::AlignTextToFramePadding();
        const ImVec2 textPos = ImGui::GetCursorScreenPos();
        ImGui::TextColored(theme::kTextMuted, "%s", info.label);
        KeepClickable();
        const float pulse = status == gamelink::Status::Active
                                ? 0.75f + 0.25f * std::sin(static_cast<float>(ImGui::GetTime()) * 3.0f)
                                : 1.0f;
        const float dotY  = textPos.y + ImGui::GetFrameHeight() * 0.5f;
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(textPos.x - dotR - S(6.0f), dotY), dotR, Col(info.color, pulse));
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s\n\nUsed by No Hit Delay, Inventory, Items,\nAllow Breaking Blocks and in-game messages",
                              info.detail);
    }

    char                g_nameBuffer[profiles::kMaxNameLength + 1] = {};
    profiles::NameError g_nameError = profiles::NameError::None;

    int FilterNameChar(ImGuiInputTextCallbackData* data) {
        return (data->EventChar >= 0x20 && data->EventChar <= 0x7E) ? 0 : 1;
    }

    const char* NameErrorText(profiles::NameError error) {
        switch (error) {
        case profiles::NameError::Empty:   return "Enter a name";
        case profiles::NameError::Taken:   return "This name is already used";
        case profiles::NameError::TooMany: return "16 profiles at most";
        default:                           return nullptr;
        }
    }

    void OpenNamePopup(const char* id, const std::string& initial) {
        std::snprintf(g_nameBuffer, sizeof(g_nameBuffer), "%s", initial.c_str());
        g_nameError = profiles::NameError::None;
        ImGui::OpenPopup(id);
    }

    template <typename Submit>
    void NamePopup(const char* id, const char* title, const char* action, Submit submit) {
        if (!ImGui::BeginPopup(id)) return;
        ImGui::TextColored(theme::kTextMuted, "%s", title);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(S(200.0f));
        const bool entered = ImGui::InputText("##name", g_nameBuffer, sizeof(g_nameBuffer),
                                              ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCharFilter,
                                              FilterNameChar);
        ImGui::SameLine();
        if (ImGui::Button(action) || entered) {
            g_nameError = submit(std::string(g_nameBuffer));
            if (g_nameError == profiles::NameError::None) ImGui::CloseCurrentPopup();
        }
        if (const char* error = NameErrorText(g_nameError))
            ImGui::TextColored(theme::kOff, "%s", error);
        ImGui::EndPopup();
    }

    void ProfileSelector(const std::vector<std::string>& names, int active, bool& wantsNew, bool& wantsRename) {
        const int    count   = static_cast<int>(names.size());
        const float  frameH  = ImGui::GetFrameHeight();
        const float  width   = S(170.0f);
        const ImVec2 pos     = ImGui::GetCursorScreenPos();
        const bool   clicked = ImGui::InvisibleButton("##profileselect", ImVec2(width, frameH));
        const bool   hovered = ImGui::IsItemHovered();
        const float  hover   = Animate(AnimKey(ImGui::GetItemID(), 1), hovered ? 1.0f : 0.0f);
        const ImVec2 end(pos.x + width, pos.y + frameH);
        KeepClickable();

        if (hovered) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetTooltip("%s", count == 0 ? "No profile yet\nClick to save the current settings as a profile"
                                               : "Click to switch profile\nDouble-click to rename it");
        }
        if (active != profiles::kNone && ImGui::IsMouseHoveringRect(pos, end) &&
            ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            wantsRename = true;
        else if (clicked && count == 0)
            wantsNew = true;
        else if (clicked)
            ImGui::OpenPopup("profilelist");

        ImDrawList* dl    = ImGui::GetWindowDrawList();
        const float round = ImGui::GetStyle().FrameRounding;
        dl->AddRectFilled(pos, end, Col(Mix(theme::kPanel, theme::kTrack, hover)), round);
        dl->AddRect(pos, end, Col(Mix(theme::kBorder, theme::kAccent, 0.6f * hover)), round, 0, S(1.0f));

        const float       padX   = ImGui::GetStyle().FramePadding.x;
        const float       arrowW = S(8.0f);
        const ImVec2      arrowC(end.x - padX - arrowW * 0.5f, pos.y + frameH * 0.5f);
        const bool        none   = active == profiles::kNone;
        const std::string label  = none ? "No profile" : names[active];
        const ImVec2      ts     = ImGui::CalcTextSize(label.c_str());
        dl->PushClipRect(pos, ImVec2(arrowC.x - arrowW, end.y), true);
        dl->AddText(ImVec2(pos.x + padX, pos.y + (frameH - ts.y) * 0.5f), Col(none ? theme::kTextMuted : theme::kText),
                    label.c_str());
        dl->PopClipRect();
        dl->AddTriangleFilled(ImVec2(arrowC.x - arrowW * 0.5f, arrowC.y - S(2.0f)),
                              ImVec2(arrowC.x + arrowW * 0.5f, arrowC.y - S(2.0f)),
                              ImVec2(arrowC.x, arrowC.y + S(2.5f)), Col(theme::kTextMuted));

        ImGui::SetNextWindowPos(ImVec2(pos.x, end.y + S(4.0f)));
        ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f), ImVec2(FLT_MAX, FLT_MAX));
        if (ImGui::BeginPopup("profilelist")) {
            for (int i = 0; i < count; ++i) {
                ImGui::PushID(i);
                if (ImGui::Selectable(names[i].c_str(), i == active)) profiles::Activate(i);
                ImGui::PopID();
            }
            ImGui::EndPopup();
        }
    }

    void ProfileControls() {
        const std::vector<std::string> names  = profiles::Names();
        const int                      active = profiles::ActiveIndex();
        const int                      count  = static_cast<int>(names.size());
        bool wantsNew    = false;
        bool wantsRename = false;
        bool wantsDelete = false;

        ProfileSelector(names, active, wantsNew, wantsRename);

        ImGui::SameLine(0.0f, S(6.0f));
        ImGui::BeginDisabled(count >= profiles::kMaxProfiles);
        if (IconButton("##newprofile", Icon::Plus, "New profile from the current settings")) wantsNew = true;
        ImGui::EndDisabled();

        ImGui::SameLine(0.0f, S(6.0f));
        if (IconButton("##profilemenu", Icon::More, "Profile options")) ImGui::OpenPopup("profilemenu");
        if (ImGui::BeginPopup("profilemenu")) {
            if (ImGui::MenuItem("Rename", nullptr, false, active != profiles::kNone)) wantsRename = true;
            if (ImGui::MenuItem("Delete", nullptr, false, active != profiles::kNone)) wantsDelete = true;
            ImGui::EndPopup();
        }

        ImGui::SameLine(0.0f, S(10.0f));
        KeyChip("##profilekey", BindTarget::Profile, state::profileKey, "Key that switches to the next profile");

        if (wantsNew) OpenNamePopup("newprofile", "");
        if (wantsRename && active != profiles::kNone) OpenNamePopup("renameprofile", names[active]);
        if (wantsDelete) ImGui::OpenPopup("deleteprofile");

        NamePopup("newprofile", "New profile", "Create", [](const std::string& name) { return profiles::Create(name); });
        NamePopup("renameprofile", "Rename profile", "Save",
                  [active](const std::string& name) { return profiles::Rename(active, name); });

        if (ImGui::BeginPopup("deleteprofile")) {
            if (active != profiles::kNone) {
                ImGui::Text("Delete \"%s\"?", names[active].c_str());
                ImGui::TextColored(theme::kTextMuted, "%s", count > 1 ? "The next profile will be selected"
                                                                      : "The current settings stay as they are");
                if (ImGui::Button("Delete")) {
                    profiles::Remove(active);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
            }
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

    void WindowButtons() {
        const ImVec2 winPos = ImGui::GetWindowPos();
        const float  winW   = ImGui::GetWindowWidth();
        const ImVec2 size(S(46.0f), S(32.0f));
        ImDrawList*  dl = ImGui::GetWindowDrawList();

        const struct { const char* id; Icon icon; ImVec4 hoverColor; } buttons[] = {
            {"##minimize", Icon::Minimize, theme::kTrack},
            {"##close", Icon::Close, theme::kCloseHover},
        };
        for (int i = 0; i < 2; ++i) {
            const ImVec2 pos(winPos.x + winW - size.x * static_cast<float>(2 - i), winPos.y);
            ImGui::SetCursorScreenPos(pos);
            const bool  clicked = ImGui::InvisibleButton(buttons[i].id, size);
            const bool  hovered = ImGui::IsItemHovered();
            const float hover   = Animate(AnimKey(ImGui::GetItemID(), 1), hovered ? 1.0f : 0.0f);
            KeepClickable();
            dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), Col(buttons[i].hoverColor, hover));
            DrawIcon(dl, buttons[i].icon, ImVec2(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f),
                     Col(Mix(theme::kTextMuted, theme::kText, hover)));
            if (clicked && buttons[i].icon == Icon::Minimize) ShowWindow(g_window, SW_MINIMIZE);
            if (clicked && buttons[i].icon == Icon::Close) PostMessageW(g_window, WM_CLOSE, 0, 0);
        }
    }

    void SavedBadge() {
        const float age = static_cast<float>(ImGui::GetTime() - g_savedAt);
        if (age > kSavedShowSeconds + kSavedFadeSeconds) return;
        const float alpha = age < kSavedShowSeconds ? 1.0f : 1.0f - (age - kSavedShowSeconds) / kSavedFadeSeconds;

        const char*  text  = "Saved";
        const ImVec2 ts    = ImGui::CalcTextSize(text);
        const ImVec2 win   = ImGui::GetWindowPos();
        const float  right = win.x + ImGui::GetWindowWidth() - S(46.0f) * 2.0f - S(12.0f);
        const float  cy    = win.y + S(16.0f);
        ImDrawList*  dl    = ImGui::GetWindowDrawList();
        dl->AddText(ImVec2(right - ts.x, cy - ts.y * 0.5f), Col(theme::kTextMuted, alpha), text);
        DrawIcon(dl, Icon::Check, ImVec2(right - ts.x - S(10.0f), cy), Col(theme::kOn, alpha));
    }

    void Header() {
        const ImVec2 start  = ImGui::GetCursorPos();
        const ImVec2 win    = ImGui::GetWindowPos();
        const float  fullW  = ImGui::GetContentRegionAvail().x;
        const float  logoH  = S(64.0f);
        const float  logoW  = logoH * g_logoAspect;
        const float  rowY   = start.y + (logoH - ImGui::GetFrameHeight()) * 0.5f + S(6.0f);

        if (g_logo)
            ImGui::Image(ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(g_logo))), ImVec2(logoW, logoH));
        else
            ImGui::Dummy(ImVec2(logoH, logoH));

        ImGui::SetCursorPos(ImVec2(start.x + logoW + S(24.0f), rowY));
        ProfileControls();

        ImGui::SetCursorPos(ImVec2(start.x, rowY));
        LinkIndicator(start.x + fullW);

        ImGui::PushClipRect(win, ImVec2(win.x + ImGui::GetWindowWidth(), win.y + ImGui::GetWindowHeight()), false);
        WindowButtons();
        SavedBadge();
        ImGui::PopClipRect();

        const float bottom = start.y + logoH + S(12.0f);
        g_headerBottom     = win.y + bottom;
        ImGui::SetCursorPos(ImVec2(start.x, bottom));
    }

    constexpr double kBurstGapMs   = 600.0;
    constexpr size_t kGraphSamples = 80;

    bool       g_testOpen  = false;
    TestTarget g_testShown = TestTarget::Left;

    struct BurstStats {
        std::vector<float> cps;
        double             average      = 0.0;
        double             longestGapMs = 0.0;
        int                clicks       = 0;
    };

    BurstStats LastBurst(bool left) {
        const std::vector<double> times = state::RecentClicks(left);
        BurstStats stats;
        if (times.empty()) return stats;

        size_t first = times.size() - 1;
        while (first > 0 && times[first] - times[first - 1] < kBurstGapMs) --first;
        stats.clicks = static_cast<int>(times.size() - first);
        for (size_t i = first + 1; i < times.size(); ++i) {
            const double gap   = times[i] - times[i - 1];
            stats.longestGapMs = std::max(stats.longestGapMs, gap);
            stats.cps.push_back(static_cast<float>(1000.0 / std::max(gap, 1.0)));
        }
        if (stats.cps.size() > kGraphSamples)
            stats.cps.erase(stats.cps.begin(), stats.cps.end() - static_cast<std::ptrdiff_t>(kGraphSamples));
        if (stats.clicks >= 2 && times.back() > times[first])
            stats.average = (stats.clicks - 1) * 1000.0 / (times.back() - times[first]);
        return stats;
    }

    bool TestBar(float width) {
        const float  frameH  = ImGui::GetFrameHeight();
        const ImVec2 pos     = ImGui::GetCursorScreenPos();
        const bool   clicked = ImGui::InvisibleButton("##testbar", ImVec2(width, frameH));
        const bool   hovered = ImGui::IsItemHovered();
        const float  hover   = Animate(AnimKey(ImGui::GetItemID(), 1), hovered ? 1.0f : 0.0f);
        const float  open    = Animate(AnimKey(ImGui::GetItemID(), 2), g_testOpen ? 1.0f : 0.0f);
        if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

        ImDrawList*  dl    = ImGui::GetWindowDrawList();
        const float  cy    = pos.y + frameH * 0.5f;
        const ImVec2 arrow(pos.x + S(5.0f), cy);
        const float  size  = S(4.0f);
        const float  angle = open * 1.5707963f;
        auto rotate = [&](float x, float y) {
            return ImVec2(arrow.x + x * std::cos(angle) - y * std::sin(angle), arrow.y + x * std::sin(angle) + y * std::cos(angle));
        };
        const ImU32 color = Col(Mix(theme::kTextMuted, theme::kText, hover));
        dl->AddTriangleFilled(rotate(-size * 0.6f, -size), rotate(-size * 0.6f, size), rotate(size, 0.0f), color);

        const char*  title = "CLICK TEST";
        const ImVec2 ts    = ImGui::CalcTextSize(title);
        dl->AddText(g_bold, ImGui::GetFontSize(), ImVec2(pos.x + S(18.0f), cy - ts.y * 0.5f), Col(Mix(theme::kTextMuted, theme::kAccent, std::max(hover, open))), title);
        const char*  hint  = "Try your settings without Minecraft";
        const ImVec2 hs    = ImGui::CalcTextSize(hint);
        dl->AddText(ImVec2(pos.x + width - hs.x, cy - hs.y * 0.5f), Col(theme::kTextMuted), hint);
        return clicked;
    }

    void DrawGraph(const ImVec2& min, const ImVec2& max, const BurstStats& stats, float lowCps, float highCps) {
        ImDrawList* dl   = ImGui::GetWindowDrawList();
        const float padX = S(14.0f);
        const float padY = S(16.0f);

        float lo = lowCps;
        float hi = highCps;
        for (float v : stats.cps) {
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
        lo = std::max(0.0f, lo - 2.0f);
        hi += 2.0f;
        const float x0 = min.x + padX;
        const float x1 = max.x - padX;
        const float y0 = max.y - padY;
        const float y1 = min.y + padY;
        auto toY = [&](float v) { return y0 + (y1 - y0) * (v - lo) / (hi - lo); };

        for (float guide : {lowCps, highCps}) {
            const float y = toY(guide);
            dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), Col(theme::kBorder), S(1.0f));
            const std::string label = FormatValue(guide);
            dl->AddText(ImVec2(x0, y - ImGui::GetFontSize() - S(1.0f)), Col(theme::kTextMuted, 0.8f), label.c_str());
        }

        if (stats.cps.size() < 2) return;
        std::vector<ImVec2> points;
        const float step = (x1 - x0) / static_cast<float>(kGraphSamples - 1);
        const float start = x1 - step * static_cast<float>(stats.cps.size() - 1);
        for (size_t i = 0; i < stats.cps.size(); ++i)
            points.emplace_back(start + step * static_cast<float>(i), toY(stats.cps[i]));
        dl->AddPolyline(points.data(), static_cast<int>(points.size()), Col(theme::kAccent), 0, S(2.0f));
        dl->AddCircleFilled(points.back(), S(3.0f), Col(theme::kText));
    }

    void TestPanel(const Settings& s) {
        const float width = ImGui::GetContentRegionAvail().x;
        if (TestBar(width)) g_testOpen = !g_testOpen;
        if (!g_testOpen) {
            state::testing = TestTarget::None;
            return;
        }

        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const ImVec2 size(width, S(130.0f));
        ImGui::InvisibleButton("##testpad", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        TestTarget target = TestTarget::None;
        if (ImGui::IsItemActive()) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left))       target = TestTarget::Left;
            else if (ImGui::IsMouseDown(ImGuiMouseButton_Right)) target = TestTarget::Right;
        }
        state::testing = target;
        if (target != TestTarget::None) g_testShown = target;

        const bool   left   = g_testShown == TestTarget::Left;
        const float  active = Animate(AnimKey(ImGui::GetItemID(), 1), target != TestTarget::None ? 1.0f : 0.0f);
        const ImVec2 end(pos.x + size.x, pos.y + size.y);
        ImDrawList*  dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(pos, end, Col(theme::kPanel), S(8.0f));
        dl->AddRect(pos, end, Col(Mix(theme::kBorder, theme::kAccent, active)), S(8.0f), 0, S(1.0f));

        const BurstStats stats = LastBurst(left);
        DrawGraph(pos, end, stats, left ? s.leftMinCps : s.rightMinCps, left ? s.leftMaxCps : s.rightMaxCps);

        const char*  column = left ? "LEFT CLICK" : "RIGHT CLICK";
        const ImVec2 cs     = ImGui::CalcTextSize(column);
        dl->AddText(ImVec2(end.x - cs.x - S(14.0f), pos.y + S(8.0f)), Col(theme::kTextMuted), column);
        if (stats.cps.size() < 2) {
            const char*  hint = "Hold left or right click here";
            const ImVec2 hs   = ImGui::CalcTextSize(hint);
            dl->AddText(ImVec2(pos.x + (size.x - hs.x) * 0.5f, pos.y + (size.y - hs.y) * 0.5f), Col(theme::kText), hint);
        }

        ImGui::TextColored(theme::kTextMuted, "%.1f CPS average   ·   longest gap %d ms   ·   %d clicks",
                           stats.average, static_cast<int>(std::lround(stats.longestGapMs)), stats.clicks);
    }

    void SaveIfChanged(const Settings& s) {
        const Keys     keys     = Keys::Current();
        const uint32_t revision = profiles::Revision();
        if (s == g_savedSettings && keys == g_savedKeys && revision == g_savedRevision) return;
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) return;
        config::Save();
        g_savedSettings = s;
        g_savedKeys     = keys;
        g_savedRevision = revision;
        g_savedAt       = ImGui::GetTime();
    }
}

namespace gui {
    bool Init(HWND window, ID3D11Device* device, ID3D11DeviceContext* context, float dpiScale, ImFont* boldFont) {
        g_window        = window;
        g_scale         = dpiScale;
        g_bold          = boldFont;
        g_savedSettings = state::GetSettings();
        g_savedKeys     = Keys::Current();
        g_savedRevision = profiles::Revision();
        return LoadLogo(device, context);
    }

    void Shutdown() {
        if (g_logo) { g_logo->Release(); g_logo = nullptr; }
    }

    bool IsDragArea(float x, float y) {
        if (g_popupOpen || y < 0.0f || y >= g_headerBottom) return false;
        return std::none_of(g_clickable.begin(), g_clickable.end(), [&](const Rect& r) { return r.Contains(x, y); });
    }

    float Render() {
        g_clickable.clear();
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::Begin("##main", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

        Settings       s        = state::GetSettings();
        Settings       before   = s;
        const uint32_t revision = profiles::Revision();

        Header();
        if (profiles::Revision() != revision) s = before = state::GetSettings();
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, S(2.0f)));

        if (ImGui::BeginTable("##cols", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            LeftColumn(s);
            ImGui::TableSetColumnIndex(1);
            RightColumn(s);
            ImGui::EndTable();
        }

        ImGui::Dummy(ImVec2(0.0f, S(2.0f)));
        ImGui::Separator();
        TestPanel(s);

        if (!(s == before)) state::SetSettings(s);
        SaveIfChanged(s);
        g_popupOpen = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);

        const float height = ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + ImGui::GetStyle().WindowPadding.y;
        ImGui::End();
        return height;
    }
}
