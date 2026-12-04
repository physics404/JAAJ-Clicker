#include "core/GameLink.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/State.h"
#include "resource.h"

namespace {
    constexpr DWORD     kPollMs            = 500;
    constexpr DWORD     kLoadTimeoutMs     = 5000;
    constexpr ULONGLONG kRetryInjectMs     = 10000;
    constexpr ULONGLONG kStateFreshMs      = 250;
    constexpr wchar_t   kLegacyGameClass[] = L"LWJGL";

    std::thread        g_thread;
    HANDLE             g_stopEvent = nullptr;
    HANDLE             g_mapping   = nullptr;
    gamelink::Channel* g_channel   = nullptr;
    std::wstring       g_payloadPath;

    std::mutex         g_noticeMutex;
    gamelink::Channel* g_noticeChannel = nullptr;

    void SetNoticeChannel(gamelink::Channel* channel) {
        std::lock_guard lock(g_noticeMutex);
        g_noticeChannel = channel;
    }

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
        HANDLE marker = OpenMutexW(SYNCHRONIZE, FALSE, gamelink::MarkerName(pid).c_str());
        if (!marker) return false;
        CloseHandle(marker);
        return true;
    }

    std::wstring ExtractPayload() {
        HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_PAYLOAD), RT_RCDATA);
        HGLOBAL mem = res ? LoadResource(nullptr, res) : nullptr;
        const auto* data = mem ? static_cast<const unsigned char*>(LockResource(mem)) : nullptr;
        const DWORD size = res ? SizeofResource(nullptr, res) : 0;
        if (!data || size == 0) return {};

        uint32_t hash = 2166136261u;
        for (DWORD i = 0; i < size; ++i) hash = (hash ^ data[i]) * 16777619u;

        wchar_t temp[MAX_PATH] = {};
        if (!GetTempPathW(MAX_PATH, temp)) return {};
        const std::wstring dir = std::wstring(temp) + L"JAAJ Clicker\\";
        CreateDirectoryW(dir.c_str(), nullptr);

        wchar_t name[32];
        std::swprintf(name, std::size(name), L"JAAJPayload-%08X.dll", hash);
        const std::wstring path = dir + name;

        WIN32_FILE_ATTRIBUTE_DATA info{};
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info) && info.nFileSizeHigh == 0 && info.nFileSizeLow == size)
            return path;

        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return {};
        DWORD written = 0;
        const bool ok = WriteFile(file, data, size, &written, nullptr) && written == size;
        CloseHandle(file);
        if (!ok) {
            DeleteFileW(path.c_str());
            return {};
        }
        return path;
    }

    bool Inject(DWORD pid, const std::wstring& dll) {
        HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_OPERATION |
                                     PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, pid);
        if (!process) return false;

        BOOL wow64 = TRUE;
        const auto loadLibrary = reinterpret_cast<LPTHREAD_START_ROUTINE>(
            reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW")));
        const SIZE_T bytes  = (dll.size() + 1) * sizeof(wchar_t);
        void*        remote = nullptr;
        bool         ok     = loadLibrary && IsWow64Process(process, &wow64) && !wow64;

        if (ok) remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        ok = remote && WriteProcessMemory(process, remote, dll.c_str(), bytes, nullptr);

        bool finished = !ok;
        if (ok) {
            HANDLE thread = CreateRemoteThread(process, nullptr, 0, loadLibrary, remote, 0, nullptr);
            DWORD  module = 0;
            finished = thread && WaitForSingleObject(thread, kLoadTimeoutMs) == WAIT_OBJECT_0;
            ok = finished && GetExitCodeThread(thread, &module) && module != 0;
            if (thread) CloseHandle(thread);
        }

        if (remote && finished) VirtualFreeEx(process, remote, 0, MEM_RELEASE);
        CloseHandle(process);
        return ok;
    }

    void Run() {
        std::map<DWORD, ULONGLONG> lastAttempt;

        while (WaitForSingleObject(g_stopEvent, kPollMs) == WAIT_TIMEOUT) {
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

                if (g_payloadPath.empty()) g_payloadPath = ExtractPayload();
                if (g_payloadPath.empty() || !Inject(pid, g_payloadPath))
                    SetStatus(gamelink::Status::InjectFailed);
                g_channel->heartbeat = GetTickCount64();
            }
        }
    }
}

namespace gamelink {
    bool Start() {
        g_mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Channel), kMappingName);
        if (!g_mapping) return false;
        g_channel = static_cast<Channel*>(MapViewOfFile(g_mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(Channel)));
        g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!g_channel || !g_stopEvent) {
            Stop();
            return false;
        }

        g_channel->unload     = 0;
        g_channel->noHitDelay = 1;
        g_channel->heartbeat  = GetTickCount64();
        g_channel->stateTick  = 0;
        SetStatus(Status::Waiting);
        SetNoticeChannel(g_channel);
        g_thread = std::thread(Run);
        return true;
    }

    void Stop() {
        SetNoticeChannel(nullptr);
        if (g_thread.joinable()) {
            SetEvent(g_stopEvent);
            g_thread.join();
        }
        if (g_channel) {
            g_channel->noHitDelay = 0;
            g_channel->unload     = 1;
            UnmapViewOfFile(g_channel);
            g_channel = nullptr;
        }
        if (g_mapping)   { CloseHandle(g_mapping);   g_mapping   = nullptr; }
        if (g_stopEvent) { CloseHandle(g_stopEvent); g_stopEvent = nullptr; }
    }

    Status GetStatus() {
        return g_channel ? static_cast<Status>(g_channel->status.load()) : Status::Idle;
    }

    void Notify(const std::string& text) {
        std::lock_guard lock(g_noticeMutex);
        if (!g_noticeChannel) return;
        Channel& channel = *g_noticeChannel;

        const uint32_t sequence = channel.noticeSequence.load(std::memory_order_relaxed);
        channel.noticeSequence.store(sequence + 1, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        const size_t length = std::min(text.size(), kNoticeSize - 1);
        std::memcpy(channel.notice, text.data(), length);
        channel.notice[length] = '\0';
        channel.noticeSequence.store(sequence + 2, std::memory_order_release);
    }

    std::optional<GameState> LiveState(HWND minecraft) {
        if (!g_channel || !minecraft) return std::nullopt;
        DWORD pid = 0;
        GetWindowThreadProcessId(minecraft, &pid);
        if (pid == 0 || g_channel->gamePid != pid) return std::nullopt;
        const ULONGLONG updated = g_channel->stateTick;
        if (GetTickCount64() - updated > kStateFreshMs) return std::nullopt;
        return GameState{g_channel->inMenu != 0, g_channel->inContainer != 0, g_channel->heldItemId,
                         g_channel->lookingAtBlock != 0};
    }
}
