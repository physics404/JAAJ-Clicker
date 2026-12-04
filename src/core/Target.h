#pragma once
#include <windows.h>

#include "core/GameLinkChannel.h"

struct GameView {
    bool inGame         = false;
    bool inContainer    = false;
    bool lookingAtBlock = false;
    int  heldItemId     = gamelink::kUnknownItem;
    bool live           = false;
};

HWND GetMinecraftWindow();

GameView ObserveGame(HWND minecraft);

bool IsInGame(HWND minecraft);

bool IsMinecraftMenuOpen();
