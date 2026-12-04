#include "ui/Gui.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>

#include "config/Config.h"
#include "core/GameLink.h"
#include "core/Input.h"
#include "core/Items.h"
#include "core/State.h"
#include "resource.h"
#include "ui/Theme.h"

#pragma warning(push, 0)
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#pragma warning(pop)

namespace {
    float                     g_scale = 1.0f;
    ImFont*                   g_bold  = nullptr;
    ID3D11ShaderResourceView* g_logo  = nullptr;
    float                     g_logoAspect = 1.0f;

    struct Keys {
        int left = 0, right = 0;
        bool operator==(const Keys&) const = default;
        static Keys Current() { return {state::leftKey, state::rightKey}; }
    };

    Settings g_savedSettings;
    Keys     g_savedKeys;

    float S(float v) { return v * g_scale; }

    ImU32 Col(const ImVec4& c, float alpha = 1.0f) {
        return ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, c.w * alpha));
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

    bool Slider(const char* id, float* lo, float* hi, float vmin, float vmax, float width) {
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

        bool changed = false;
        if (active && grabbed && ImGui::GetIO().MouseDelta.x != 0.0f) {
            float v = toV(mx);
            if (grabbed == 1) {
                if (hi) v = std::min(v, *hi);
                if (v != *lo) { *lo = v; changed = true; }
            } else {
                v = std::max(v, *lo);
                if (v != *hi) { *hi = v; changed = true; }
            }
        }
        if (!active) grabbed = 0;
        store->SetInt(key, grabbed);

        if (hovered || active) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

        ImDrawList* dl   = ImGui::GetWindowDrawList();
        const float th   = S(2.0f);
        const float fill0 = hi ? toX(*lo) : x0;
        const float fill1 = hi ? toX(*hi) : toX(*lo);
        dl->AddRectFilled(ImVec2(x0, cy - th), ImVec2(x1, cy + th), Col(theme::kTrack), th);
        dl->AddRectFilled(ImVec2(fill0, cy - th), ImVec2(fill1, cy + th), Col(theme::kAccent), th);

        auto handle = [&](float v, int which) {
            const float rr = (active && grabbed == which) ? r + S(1.0f) : r;
            dl->AddCircleFilled(ImVec2(toX(v), cy), rr, Col(theme::kAccent));
            dl->AddCircleFilled(ImVec2(toX(v), cy), rr - S(2.5f), Col(theme::kText));
        };
        handle(*lo, 1);
        if (hi) handle(*hi, 2);
        return changed;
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

    void ColumnHeader(const Column& c, const char* title, const char* id, bool* enabled, float measuredCps) {
        ImGui::AlignTextToFramePadding();
        if (g_bold) ImGui::PushFont(g_bold, 0.0f);
        ImGui::TextColored(theme::kAccent, "%s", title);
        if (g_bold) ImGui::PopFont();

        char cps[24];
        std::snprintf(cps, sizeof(cps), "%.1f CPS", static_cast<double>(measuredCps));
        const float boxX = c.x + c.w - ImGui::GetFrameHeight();
        ImGui::SameLine();
        ImGui::SetCursorPosX(boxX - ImGui::GetStyle().ItemSpacing.x * 2.0f - ImGui::CalcTextSize(cps).x);
        ImGui::TextColored(measuredCps > 0.0f ? theme::kOn : theme::kTextMuted, "%s", cps);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Real clicks sent during the last second");

        ImGui::SameLine();
        ImGui::SetCursorPosX(boxX);
        ImGui::Checkbox(id, enabled);
    }

    void Label(const Column& c, const char* text) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(theme::kTextMuted, "%s", text);
        ImGui::SameLine();
        ImGui::SetCursorPosX(c.x + c.labelW);
    }

    float RemainingWidth(const Column& c) {
        return c.x + c.w - c.valueW - ImGui::GetStyle().ItemSpacing.x - ImGui::GetCursorPosX();
    }

    void ValueEditor(const Column& c, const char* id, float* lo, float* hi, float vmin, float vmax) {
        const std::string text = FormatRange(*lo, hi);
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
        if (clicked) {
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

    std::string KeyLabel(BindTarget target, int vk) {
        return state::binding == target ? "Press a key..." : input::KeyName(vk);
    }

    float KeyButtonWidth(const std::string& label) {
        return std::max(ImGui::CalcTextSize(label.c_str()).x + S(24.0f), S(80.0f));
    }

    void KeyButton(const char* id, BindTarget target, const std::string& label, float width, const char* tooltip) {
        const bool binding = state::binding == target;
        if (binding) {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::kAccentDark);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::kAccentDark);
        }
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, S(1.0f));
        ImGui::PushStyleColor(ImGuiCol_Border, binding ? theme::kAccent : theme::kBorder);
        if (ImGui::Button((label + id).c_str(), ImVec2(width, ImGui::GetFrameHeight())))
            state::binding = binding ? BindTarget::None : target;
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
        if (binding) ImGui::PopStyleColor(2);
        if (!binding && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip);
    }

    void ColumnKeyRow(const Column& c, const char* id, BindTarget target, int vk) {
        Label(c, "Key");
        const std::string label = KeyLabel(target, vk);
        KeyButton(id, target, label, KeyButtonWidth(label),
                  "Turns this column on / off\nClick, then press a key\nEsc: cancel · Delete: none");
    }

    void CpsRow(const Column& c, const char* sliderId, const char* editorId, float* lo, float* hi) {
        Label(c, "CPS");
        Slider(sliderId, lo, hi, limits::kMinCps, limits::kMaxCps, RemainingWidth(c));
        ValueEditor(c, editorId, lo, hi, limits::kMinCps, limits::kMaxCps);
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

    void InlineToggle(float rightEdge, const char* label, const char* id, bool* value, const std::string& tooltip) {
        const float boxX = rightEdge - ImGui::GetFrameHeight();
        ImGui::SetCursorPosX(boxX - ImGui::GetStyle().ItemSpacing.x - ImGui::CalcTextSize(label).x);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(theme::kTextMuted, "%s", label);
        const bool labelHovered = ImGui::IsItemHovered();
        ImGui::SameLine();
        ImGui::SetCursorPosX(boxX);
        ImGui::Checkbox(id, value);
        if (labelHovered || ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip.c_str());
    }

    void LeftColumn(Settings& s) {
        const Column c = BeginColumn();
        ColumnHeader(c, "LEFT CLICK", "##left", &s.leftEnabled, state::leftMeasuredCps);

        ImGui::BeginDisabled(!s.leftEnabled);
        CpsRow(c, "##leftcps", "leftcpsedit", &s.leftMinCps, &s.leftMaxCps);

        Label(c, "Jitter");
        ImGui::Checkbox("##jitter", &s.jitter);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Small aim movements while clicking\nThe slider sets the strength (pixels)");
        ImGui::SameLine(0.0f, S(14.0f));
        ImGui::BeginDisabled(!s.jitter);
        Slider("##jitterstrength", &s.jitterStrength, nullptr, limits::kMinJitter, limits::kMaxJitter, RemainingWidth(c));
        ValueEditor(c, "jitteredit", &s.jitterStrength, nullptr, limits::kMinJitter, limits::kMaxJitter);
        ImGui::EndDisabled();

        Label(c, "Inventory");
        ImGui::Checkbox("##inventory", &s.inventory);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", WithLinkStatus("Keep clicking in inventories and containers (chest, furnace...)\n"
                                                   "Never in the chat or the pause menu").c_str());
        ImGui::SameLine();
        InlineToggle(c.x + c.w, "Allow Breaking Blocks", "##breakblocks", &s.allowBreakingBlocks,
                     WithLinkStatus("Holds the click instead of spamming while you aim at a block\n"
                                    "Clicking resumes as soon as you aim at a player or the air"));
        ImGui::EndDisabled();

        ColumnKeyRow(c, "###leftkey", BindTarget::Left, state::leftKey);
    }

    void ItemButtons(const Column& c, uint8_t& mask) {
        const int   n   = items::kCategoryCount;
        const float gap = S(6.0f);
        const float h   = ImGui::GetFrameHeight();
        const float w   = (c.w - gap * static_cast<float>(n - 1)) / static_cast<float>(n);
        ImDrawList* dl  = ImGui::GetWindowDrawList();

        for (int i = 0; i < n; ++i) {
            if (i) ImGui::SameLine(0.0f, gap);
            ImGui::PushID(i);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##item", ImVec2(w, h)))
                mask = static_cast<uint8_t>(mask ^ (1u << i));
            const bool hovered = ImGui::IsItemHovered();
            const bool on      = (mask >> i) & 1;
            if (hovered) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ImGui::SetTooltip("%s", items::kCategories[i].description);
            }

            const ImVec2 q(p.x + w, p.y + h);
            const float  round = S(5.0f);
            dl->AddRectFilled(p, q, Col(on ? theme::kAccentDark : theme::kTrack, hovered ? 1.0f : 0.85f), round);
            if (on) dl->AddRect(p, q, Col(theme::kAccent), round, 0, S(1.5f));

            const char*  label = items::kCategories[i].label;
            const ImVec2 ts    = ImGui::CalcTextSize(label);
            dl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f),
                        Col(on ? theme::kText : theme::kTextMuted), label);
            ImGui::PopID();
        }
    }

    void RightColumn(Settings& s) {
        const Column c = BeginColumn();
        ColumnHeader(c, "RIGHT CLICK", "##right", &s.rightEnabled, state::rightMeasuredCps);

        ImGui::BeginDisabled(!s.rightEnabled);
        CpsRow(c, "##rightcps", "rightcpsedit", &s.rightMinCps, &s.rightMaxCps);

        Label(c, "Items");
        ImGui::Checkbox("##items", &s.itemFilter);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", WithLinkStatus("Right click only works while you hold one of the selected items").c_str());

        ImGui::BeginDisabled(!s.itemFilter);
        ItemButtons(c, s.itemMask);
        ImGui::EndDisabled();
        ImGui::EndDisabled();

        ColumnKeyRow(c, "###rightkey", BindTarget::Right, state::rightKey);
    }

    void Header(Settings& s) {
        const ImVec2 start = ImGui::GetCursorPos();
        const float  fullW = ImGui::GetContentRegionAvail().x;
        const float  logoH = S(64.0f);
        const float  midY  = start.y + logoH * 0.5f;

        if (g_logo)
            ImGui::Image(ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(g_logo))),
                         ImVec2(logoH * g_logoAspect, logoH));
        else
            ImGui::Dummy(ImVec2(logoH, logoH));

        ImGui::SetCursorPos(ImVec2(start.x, midY - ImGui::GetFrameHeight() * 0.5f));
        InlineToggle(start.x + fullW, "No Hit Delay", "##nohitdelay", &s.noHitDelay,
                     WithLinkStatus("Removes the 1.8 hit delay after a missed hit"));

        ImGui::SetCursorPos(ImVec2(start.x, start.y + logoH + S(12.0f)));
    }

    void SaveIfChanged(const Settings& s) {
        const Keys keys = Keys::Current();
        if (s == g_savedSettings && keys == g_savedKeys) return;
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) return;
        config::Save();
        g_savedSettings = s;
        g_savedKeys     = keys;
    }
}

namespace gui {
    bool Init(ID3D11Device* device, ID3D11DeviceContext* context, float dpiScale, ImFont* boldFont) {
        g_scale         = dpiScale;
        g_bold          = boldFont;
        g_savedSettings = state::GetSettings();
        g_savedKeys     = Keys::Current();
        return LoadLogo(device, context);
    }

    void Shutdown() {
        if (g_logo) { g_logo->Release(); g_logo = nullptr; }
    }

    float Render() {
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::Begin("##main", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

        Settings s = state::GetSettings();
        const Settings before = s;

        Header(s);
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

        if (!(s == before)) state::SetSettings(s);
        SaveIfChanged(s);

        const float height = ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + ImGui::GetStyle().WindowPadding.y;
        ImGui::End();
        return height;
    }
}
