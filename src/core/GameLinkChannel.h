#pragma once
#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace gamelink {
    enum class Status : uint32_t { Idle, Waiting, Active, Unsupported, InjectFailed };

    inline constexpr size_t kNoticeSize = 128;

    struct Channel {
        std::atomic<uint32_t> noHitDelay;
        std::atomic<uint32_t> unload;
        std::atomic<uint32_t> status;
        std::atomic<uint64_t> heartbeat;

        std::atomic<uint32_t> gamePid;
        std::atomic<uint32_t> inMenu;
        std::atomic<uint32_t> inContainer;
        std::atomic<int32_t>  heldItemId;
        std::atomic<uint32_t> lookingAtBlock;
        std::atomic<uint64_t> stateTick;

        std::atomic<uint32_t> noticeSequence;
        char                  notice[kNoticeSize];
    };
    static_assert(std::atomic<uint32_t>::is_always_lock_free && std::atomic<uint64_t>::is_always_lock_free);

    inline constexpr wchar_t  kMappingName[]      = L"Local\\JAAJClicker_GameLink";
    inline constexpr uint64_t kHeartbeatTimeoutMs = 15000;
    inline constexpr int32_t  kUnknownItem        = -1;
    inline constexpr int32_t  kEmptyHand          = 0;

    inline std::wstring MarkerName(DWORD pid) {
        return L"Local\\JAAJClicker_GameLink_" + std::to_wstring(pid);
    }
}
