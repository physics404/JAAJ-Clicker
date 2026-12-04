#pragma once
#include <windows.h>

#include <optional>

#include "core/GameLinkChannel.h"

namespace gamelink {
    struct GameState {
        bool inMenu;
        bool inContainer;
        int  heldItemId;
        bool lookingAtBlock;
    };

    bool   Start();
    void   Stop();
    Status GetStatus();

    std::optional<GameState> LiveState(HWND minecraft);
}
