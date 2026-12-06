#include "core/Target.h"

#include <cstdint>
#include <cwchar>
#include <iterator>
#include <unordered_map>
#include <vector>

#include "core/GameLink.h"

namespace {
    bool ReadBitmap(HDC dc, HBITMAP bmp, std::vector<uint32_t>& px, int& w, int& h) {
        BITMAP bm{};
        if (!GetObjectW(bmp, sizeof(bm), &bm)) return false;
        w = bm.bmWidth;
        h = bm.bmHeight;
        BITMAPINFO bi{};
        bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth       = w;
        bi.bmiHeader.biHeight      = -h;
        bi.bmiHeader.biPlanes      = 1;
        bi.bmiHeader.biBitCount    = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        px.assign(static_cast<size_t>(w) * h, 0);
        return GetDIBits(dc, bmp, 0, static_cast<UINT>(h), px.data(), &bi, DIB_RGB_COLORS) == h;
    }

    bool ComputeBlank(HCURSOR cursor) {
        ICONINFO ii{};
        if (!GetIconInfo(cursor, &ii)) return false;

        bool blank = false;
        HDC dc = GetDC(nullptr);
        std::vector<uint32_t> mask, color;
        int mw = 0, mh = 0, cw = 0, ch = 0;

        if (ReadBitmap(dc, ii.hbmMask, mask, mw, mh)) {
            if (!ii.hbmColor) {
                const size_t half = static_cast<size_t>(mw) * (mh / 2);
                blank = true;
                for (size_t i = 0; i < half && blank; ++i)
                    blank = (mask[i] & 0xFFFFFF) != 0 && (mask[half + i] & 0xFFFFFF) == 0;
            } else if (ReadBitmap(dc, ii.hbmColor, color, cw, ch) && cw == mw && ch == mh) {
                bool hasAlpha = false;
                for (uint32_t p : color) if (p >> 24) { hasAlpha = true; break; }
                blank = true;
                for (size_t i = 0; i < color.size() && blank; ++i) {
                    const bool visible = hasAlpha ? (color[i] >> 24) != 0
                                                  : !((mask[i] & 0xFFFFFF) != 0 && (color[i] & 0xFFFFFF) == 0);
                    blank = !visible;
                }
            }
        }

        ReleaseDC(nullptr, dc);
        if (ii.hbmMask)  DeleteObject(ii.hbmMask);
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        return blank;
    }

    bool IsBlankCursor(HCURSOR cursor) {
        thread_local std::unordered_map<HCURSOR, bool> cache;
        if (auto it = cache.find(cursor); it != cache.end()) return it->second;
        if (cache.size() > 64) cache.clear();
        return cache[cursor] = ComputeBlank(cursor);
    }

    bool IsCursorClippedTo(HWND hwnd) {
        RECT clip{}, win{};
        if (!GetClipCursor(&clip) || !GetWindowRect(hwnd, &win)) return false;
        const RECT screen{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                          GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                          GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
        if (EqualRect(&clip, &screen)) return false;
        return clip.left >= win.left && clip.top >= win.top && clip.right <= win.right && clip.bottom <= win.bottom;
    }

    bool IsCursorInGame(HWND minecraft) {
        CURSORINFO ci{};
        ci.cbSize = sizeof(ci);
        if (GetCursorInfo(&ci)) {
            if (!(ci.flags & CURSOR_SHOWING) || !ci.hCursor) return true;
            if (IsBlankCursor(ci.hCursor)) return true;
        }
        return IsCursorClippedTo(minecraft);
    }
}

HWND GetMinecraftWindow() {
    HWND hwnd = GetForegroundWindow();
    if (!hwnd) return nullptr;

    wchar_t cls[64] = {};
    if (!GetClassNameW(hwnd, cls, static_cast<int>(std::size(cls))))
        return nullptr;

    if (wcscmp(cls, L"LWJGL") == 0 || wcscmp(cls, L"GLFW30") == 0)
        return hwnd;
    return nullptr;
}

GameView ObserveGame(HWND minecraft) {
    if (const auto live = gamelink::LiveState(minecraft)) {
        GameView view;
        view.inGame         = !live->inMenu;
        view.inContainer    = live->inContainer;
        view.lookingAtBlock = !live->inMenu && live->lookingAtBlock;
        view.heldItemId     = live->heldItemId;
        view.live           = true;
        view.combat         = {!live->inMenu && live->lookingAtPlayer, live->targetId, live->targetHurts,
                               live->targetHurtAtMs, live->selfHurts, live->selfHurtAtMs};
        return view;
    }

    GameView view;
    view.inGame      = IsCursorInGame(minecraft);
    view.inContainer = !view.inGame;
    return view;
}

bool IsInGame(HWND minecraft) {
    return ObserveGame(minecraft).inGame;
}

bool IsMinecraftMenuOpen() {
    HWND mc = GetMinecraftWindow();
    return mc && !IsInGame(mc);
}
