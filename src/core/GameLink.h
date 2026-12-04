#pragma once
#include <windows.h>

#include <optional>
#include <string>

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
    void   Notify(const std::string& text);

    std::optional<GameState> LiveState(HWND minecraft);
}
