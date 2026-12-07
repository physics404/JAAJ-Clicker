#include "core/GameLink.h"

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <iterator>
#include <map>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#include "core/Handle.h"
#include "core/State.h"
#include "resource.h"

namespace {
    constexpr DWORD     kPollMs            = 500;
    constexpr DWORD     kLoadTimeoutMs     = 5000;
    constexpr ULONGLONG kRetryInjectMs     = 10000;
    constexpr ULONGLONG kStateFreshMs      = 250;
    constexpr wchar_t   kLegacyGameClass[] = L"LWJGL";

    using Bytes = std::span<const unsigned char>;

    UniqueHandle                  g_stopEvent;
    UniqueHandle                  g_mapping;
    UniqueView<gamelink::Channel> g_channel;
    std::wstring                  g_payloadPath;
    std::jthread                  g_thread;

    void SetStatus(gamelink::Status status) {
        g_channel->status = static_cast<uint32_t>(status);
    }

    std::vector<DWORD> FindGameProcesses() {
        std::vector<DWORD> pids;
        EnumWindows([](HWND hwnd, LPARAM param) -> BOOL {
            wchar_t cls[16] = {};
            if (!GetClassNameW(hwnd, cls, static_cast<int>(std::size(cls))) || wcscmp(cls, kLegacyGameClass) != 0)
                return TRUE;
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            auto& found = *reinterpret_cast<std::vector<DWORD>*>(param);
            if (pid && std::find(found.begin(), found.end(), pid) == found.end())
                found.push_back(pid);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&pids));
        return pids;
    }

    bool IsLoaded(DWORD pid) {
        const UniqueHandle marker(OpenMutexW(SYNCHRONIZE, FALSE, gamelink::MarkerName(pid).c_str()));
        return static_cast<bool>(marker);
    }

    Bytes PayloadBytes() {
        HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_PAYLOAD), RT_RCDATA);
        HGLOBAL mem = res ? LoadResource(nullptr, res) : nullptr;
        const auto* data = mem ? static_cast<const unsigned char*>(LockResource(mem)) : nullptr;
        const DWORD size = res ? SizeofResource(nullptr, res) : 0;
        if (!data || size == 0) return {};
        return {data, size};
    }

    std::wstring PayloadPath(Bytes payload) {
        uint32_t hash = 2166136261u;
        for (unsigned char b : payload) hash = (hash ^ b) * 16777619u;

        wchar_t temp[MAX_PATH + 1] = {};
        if (!GetTempPathW(static_cast<DWORD>(std::size(temp)), temp)) return {};
        const std::wstring dir = std::wstring(temp) + L"JAAJ Clicker\\";
        CreateDirectoryW(dir.c_str(), nullptr);

        wchar_t name[32];
        std::swprintf(name, std::size(name), L"JAAJPayload-%08X.dll", hash);
        return dir + name;
    }

    UniqueHandle OpenDenyingWrites(const std::wstring& path) {
        return UniqueHandle(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                        FILE_ATTRIBUTE_NORMAL, nullptr));
    }

    bool Matches(HANDLE file, Bytes payload) {
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(file, &size) || size.QuadPart != static_cast<LONGLONG>(payload.size())) return false;
        std::vector<unsigned char> content(payload.size());
        DWORD read = 0;
        return ReadFile(file, content.data(), static_cast<DWORD>(content.size()), &read, nullptr) &&
               read == content.size() && std::ranges::equal(content, payload);
    }

    bool WritePayload(const std::wstring& path, Bytes payload) {
        UniqueHandle file(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!file) return false;
        DWORD written = 0;
        const bool ok = WriteFile(file.Get(), payload.data(), static_cast<DWORD>(payload.size()), &written, nullptr) &&
                        written == payload.size();
        file.Reset();
        if (!ok) DeleteFileW(path.c_str());
        return ok;
    }

    UniqueHandle LockPayload(const std::wstring& path, Bytes payload) {
        if (UniqueHandle lock = OpenDenyingWrites(path); lock && Matches(lock.Get(), payload)) return lock;
        if (!WritePayload(path, payload)) return {};
        UniqueHandle lock = OpenDenyingWrites(path);
        if (!lock || !Matches(lock.Get(), payload)) return {};
        return lock;
    }

    bool Inject(DWORD pid, const std::wstring& dll) {
        const UniqueHandle process(OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_LIMITED_INFORMATION |
                                               PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, pid));
        if (!process) return false;

        BOOL wow64 = TRUE;
        const auto loadLibrary = reinterpret_cast<LPTHREAD_START_ROUTINE>(
            reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW")));
        const SIZE_T bytes  = (dll.size() + 1) * sizeof(wchar_t);
        void*        remote = nullptr;
        bool         ok     = loadLibrary && IsWow64Process(process.Get(), &wow64) && !wow64;

        if (ok) remote = VirtualAllocEx(process.Get(), nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        ok = remote && WriteProcessMemory(process.Get(), remote, dll.c_str(), bytes, nullptr);

        bool finished = !ok;
        if (ok) {
            const UniqueHandle thread(CreateRemoteThread(process.Get(), nullptr, 0, loadLibrary, remote, 0, nullptr));
            DWORD              module = 0;
            finished = !thread || WaitForSingleObject(thread.Get(), kLoadTimeoutMs) == WAIT_OBJECT_0;
            ok = thread && finished && GetExitCodeThread(thread.Get(), &module) && module != 0;
        }

        if (remote && finished) VirtualFreeEx(process.Get(), remote, 0, MEM_RELEASE);
        return ok;
    }

    void Run(std::stop_token stop) {
        const std::stop_callback wake(stop, [] { SetEvent(g_stopEvent.Get()); });
        const Bytes              payload = PayloadBytes();
        std::map<DWORD, ULONGLONG> lastAttempt;

        while (WaitForSingleObject(g_stopEvent.Get(), kPollMs) == WAIT_TIMEOUT) {
            g_channel->noHitDelay = 1;
            g_channel->heartbeat  = GetTickCount64();

            const std::vector<DWORD> pids = FindGameProcesses();
            std::erase_if(lastAttempt, [&](const auto& entry) {
                return std::find(pids.begin(), pids.end(), entry.first) == pids.end();
            });
            if (pids.empty()) {
                SetStatus(gamelink::Status::Waiting);
                continue;
            }

            for (DWORD pid : pids) {
                if (IsLoaded(pid)) continue;
                const ULONGLONG now = GetTickCount64();
                if (auto it = lastAttempt.find(pid); it != lastAttempt.end() && now - it->second < kRetryInjectMs)
                    continue;
                lastAttempt[pid] = now;

                if (g_payloadPath.empty() && !payload.empty()) g_payloadPath = PayloadPath(payload);
                const UniqueHandle lock = g_payloadPath.empty() ? UniqueHandle{} : LockPayload(g_payloadPath, payload);
                if (!lock || !Inject(pid, g_payloadPath))
                    SetStatus(gamelink::Status::InjectFailed);
                g_channel->heartbeat = GetTickCount64();
            }
        }
    }
}

namespace gamelink {
    bool Start() {
        g_mapping = UniqueHandle(CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Channel), kMappingName));
        if (!g_mapping) return false;
        g_channel.reset(static_cast<Channel*>(MapViewOfFile(g_mapping.Get(), FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(Channel))));
        g_stopEvent = UniqueHandle(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        if (!g_channel || !g_stopEvent) {
            Stop();
            return false;
        }

        g_channel->unload     = 0;
        g_channel->noHitDelay = 1;
        g_channel->heartbeat  = GetTickCount64();
        g_channel->stateTick  = 0;
        SetStatus(Status::Waiting);
        g_thread = std::jthread(Run);
        return true;
    }

    void Stop() {
        if (g_thread.joinable()) {
            g_thread.request_stop();
            g_thread.join();
        }
        if (g_channel) {
            g_channel->noHitDelay = 0;
            g_channel->unload     = 1;
            g_channel.reset();
        }
        g_mapping.Reset();
        g_stopEvent.Reset();
    }

    Status GetStatus() {
        return g_channel ? static_cast<Status>(g_channel->status.load()) : Status::Idle;
    }

    std::optional<GameState> LiveState(HWND minecraft) {
        if (!g_channel || !minecraft) return std::nullopt;
        DWORD pid = 0;
        GetWindowThreadProcessId(minecraft, &pid);
        if (pid == 0 || g_channel->gamePid != pid) return std::nullopt;
        const ULONGLONG updated = g_channel->stateTick;
        if (GetTickCount64() - updated > kStateFreshMs) return std::nullopt;
        GameState state{};
        state.inMenu          = g_channel->inMenu != 0;
        state.inContainer     = g_channel->inContainer != 0;
        state.heldItemId      = g_channel->heldItemId;
        state.lookingAtBlock  = g_channel->lookingAtBlock != 0;
        state.lookingAtPlayer = g_channel->lookingAtPlayer != 0;
        state.targetHurts     = g_channel->targetHurts.load(std::memory_order_acquire);
        state.targetHurtAtMs  = static_cast<double>(g_channel->targetHurtAtUs) / 1000.0;
        state.targetId        = g_channel->targetId;
        state.selfHurts       = g_channel->selfHurts.load(std::memory_order_acquire);
        state.selfHurtAtMs    = static_cast<double>(g_channel->selfHurtAtUs) / 1000.0;
        return state;
    }
}
