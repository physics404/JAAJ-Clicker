#pragma once
#include <windows.h>

#include "core/Combat.h"
#include "core/GameLinkChannel.h"

struct GameView {
    bool       inGame         = false;
    bool       inContainer    = false;
    bool       lookingAtBlock = false;
    int        heldItemId     = gamelink::kUnknownItem;
    bool       live           = false;
    CombatView combat;
};

HWND GetMinecraftWindow();

GameView ObserveGame(HWND minecraft);

bool IsInGame(HWND minecraft);

bool IsMinecraftMenuOpen();
