#include "core/Input.h"

#include <windows.h>

#include <atomic>
#include <bitset>
#include <cstdio>
#include <iterator>
#include <string>
#include <thread>

#include "core/GameLink.h"
#include "core/Profiles.h"
#include "core/State.h"
#include "core/Target.h"

namespace {
    constexpr UINT  kWatchdogPeriodMs = 1000;
    constexpr DWORD kHookStaleMs      = 2000;

    std::thread        g_thread;
    std::atomic<DWORD> g_threadId{0};
    std::atomic<bool>  g_hooksOk{false};
    HHOOK              g_mouseHook    = nullptr;
    HHOOK              g_keyboardHook = nullptr;
    std::atomic<DWORD> g_lastHookTick{0};
    std::bitset<256>   g_keyDown;

    constexpr char kNoticePrefix[] = "§9JAAJ §8» §f";

    std::atomic<int>* KeyFor(BindTarget target) {
        switch (target) {
        case BindTarget::Left:    return &state::leftKey;
        case BindTarget::Right:   return &state::rightKey;
        case BindTarget::Profile: return &state::profileKey;
        default:                  return nullptr;
        }
    }

    void Bind(BindTarget target, int vk) {
        state::binding = BindTarget::None;
        std::atomic<int>* mine = KeyFor(target);
        if (!mine || vk == VK_ESCAPE) return;
        if (vk == VK_DELETE || vk == VK_BACK) { *mine = 0; return; }

        for (BindTarget other : {BindTarget::Left, BindTarget::Right, BindTarget::Profile})
            if (std::atomic<int>* key = KeyFor(other); key != mine && *key == vk) *key = 0;
        *mine = vk;
    }

    void ToggleColumn(bool left) {
        bool enabled = false;
        state::UpdateSettings([&](Settings& s) {
            bool& column = left ? s.leftEnabled : s.rightEnabled;
            column  = !column;
            enabled = column;
        });
        gamelink::Notify(std::string(kNoticePrefix) + (left ? "Left click " : "Right click ") +
                         (enabled ? "§aON" : "§cOFF"));
    }

    void NextProfile() {
        if (const auto name = profiles::ActivateNext())
            gamelink::Notify(std::string(kNoticePrefix) + "Profile §b" + *name);
    }

    void OnKeyDown(int vk) {
        if (vk <= 0 || vk > 255) return;
        const bool repeat = g_keyDown[vk];
        g_keyDown[vk] = true;
        if (repeat) return;

        const BindTarget target = state::binding;
        if (target != BindTarget::None) { Bind(target, vk); return; }

        if (vk != state::leftKey && vk != state::rightKey && vk != state::profileKey) return;
        if (IsMinecraftMenuOpen()) return;

        if (vk == state::leftKey)    ToggleColumn(true);
        if (vk == state::rightKey)   ToggleColumn(false);
        if (vk == state::profileKey) NextProfile();
    }

    void OnKeyUp(int vk) {
        if (vk > 0 && vk <= 255) g_keyDown[vk] = false;
    }

    LRESULT CALLBACK MouseProc(int code, WPARAM wp, LPARAM lp) {
        if (code == HC_ACTION) {
            g_lastHookTick = GetTickCount();
            const auto* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp);
            if (!(m->flags & LLMHF_INJECTED)) {
                const int xbtn = HIWORD(m->mouseData) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
                switch (wp) {
                case WM_LBUTTONDOWN: state::leftHeld  = true;  break;
                case WM_LBUTTONUP:   state::leftHeld  = false; break;
                case WM_RBUTTONDOWN: state::rightHeld = true;  break;
                case WM_RBUTTONUP:   state::rightHeld = false; break;
                case WM_MBUTTONDOWN: OnKeyDown(VK_MBUTTON);    break;
                case WM_MBUTTONUP:   OnKeyUp(VK_MBUTTON);      break;
                case WM_XBUTTONDOWN: OnKeyDown(xbtn);          break;
                case WM_XBUTTONUP:   OnKeyUp(xbtn);            break;
                default: break;
                }
            }
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }

    LRESULT CALLBACK KeyboardProc(int code, WPARAM wp, LPARAM lp) {
        if (code == HC_ACTION) {
            g_lastHookTick = GetTickCount();
            const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
            if (!(k->flags & LLKHF_INJECTED)) {
                const int vk = static_cast<int>(k->vkCode);
                if (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN) {
                    OnKeyDown(vk);
                } else if (wp == WM_KEYUP || wp == WM_SYSKEYUP) {
                    OnKeyUp(vk);
                }
            }
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }

    void RemoveHooks() {
        if (g_mouseHook)    { UnhookWindowsHookEx(g_mouseHook);    g_mouseHook    = nullptr; }
        if (g_keyboardHook) { UnhookWindowsHookEx(g_keyboardHook); g_keyboardHook = nullptr; }
    }

    bool InstallHooks() {
        RemoveHooks();
        HINSTANCE inst = GetModuleHandleW(nullptr);
        g_mouseHook    = SetWindowsHookExW(WH_MOUSE_LL, MouseProc, inst, 0);
        g_keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardProc, inst, 0);
        g_lastHookTick = GetTickCount();
        return g_mouseHook && g_keyboardHook;
    }

    void CALLBACK Watchdog(HWND, UINT, UINT_PTR, DWORD) {
        LASTINPUTINFO li{};
        li.cbSize = sizeof(li);
        if (!GetLastInputInfo(&li)) return;
        const LONG behind = static_cast<LONG>(li.dwTime - g_lastHookTick.load());
        if (behind > static_cast<LONG>(kHookStaleMs)) {
            InstallHooks();
            state::leftHeld  = false;
            state::rightHeld = false;
            g_keyDown.reset();
        }
    }

    void ThreadMain() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

        MSG msg;
        PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);

        g_hooksOk  = InstallHooks();
        const UINT_PTR timer = SetTimer(nullptr, 0, kWatchdogPeriodMs, Watchdog);
        g_threadId = GetCurrentThreadId();

        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        KillTimer(nullptr, timer);
        RemoveHooks();
    }

    std::string Narrow(const wchar_t* w) {
        char buf[128] = {};
        WideCharToMultiByte(CP_UTF8, 0, w, -1, buf, sizeof(buf), nullptr, nullptr);
        return buf;
    }
}

namespace input {
    bool Start() {
        g_thread = std::thread(ThreadMain);
        while (g_threadId == 0) Sleep(1);
        return g_hooksOk;
    }

    void Stop() {
        if (!g_thread.joinable()) return;
        PostThreadMessageW(g_threadId, WM_QUIT, 0, 0);
        g_thread.join();
    }

    std::string KeyName(int vk) {
        if (vk == 0) return "None";
        if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::string(1, static_cast<char>(vk));
        if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
        if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "Num " + std::to_string(vk - VK_NUMPAD0);

        switch (vk) {
        case VK_MBUTTON:  return "Middle Mouse";
        case VK_XBUTTON1: return "Mouse 4";
        case VK_XBUTTON2: return "Mouse 5";
        case VK_BACK:     return "Backspace";
        case VK_TAB:      return "Tab";
        case VK_RETURN:   return "Enter";
        case VK_SHIFT:
        case VK_LSHIFT:   return "Left Shift";
        case VK_RSHIFT:   return "Right Shift";
        case VK_CONTROL:
        case VK_LCONTROL: return "Left Ctrl";
        case VK_RCONTROL: return "Right Ctrl";
        case VK_MENU:
        case VK_LMENU:    return "Left Alt";
        case VK_RMENU:    return "Right Alt";
        case VK_PAUSE:    return "Pause";
        case VK_CAPITAL:  return "Caps Lock";
        case VK_ESCAPE:   return "Esc";
        case VK_SPACE:    return "Space";
        case VK_PRIOR:    return "Page Up";
        case VK_NEXT:     return "Page Down";
        case VK_END:      return "End";
        case VK_HOME:     return "Home";
        case VK_LEFT:     return "Left";
        case VK_UP:       return "Up";
        case VK_RIGHT:    return "Right";
        case VK_DOWN:     return "Down";
        case VK_SNAPSHOT: return "Print Screen";
        case VK_INSERT:   return "Insert";
        case VK_DELETE:   return "Delete";
        case VK_LWIN:     return "Left Win";
        case VK_RWIN:     return "Right Win";
        case VK_APPS:     return "Menu";
        case VK_MULTIPLY: return "Num *";
        case VK_ADD:      return "Num +";
        case VK_SUBTRACT: return "Num -";
        case VK_DECIMAL:  return "Num .";
        case VK_DIVIDE:   return "Num /";
        case VK_NUMLOCK:  return "Num Lock";
        case VK_SCROLL:   return "Scroll Lock";
        default: break;
        }

        const UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
        wchar_t name[64] = {};
        if (scan != 0 && GetKeyNameTextW(static_cast<LONG>((scan & 0xFF) << 16), name, static_cast<int>(std::size(name))) > 0)
            return Narrow(name);

        char fallback[16];
        std::snprintf(fallback, sizeof(fallback), "Key 0x%02X", vk);
        return fallback;
    }
}
