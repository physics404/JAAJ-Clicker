#include <windows.h>

#include <cstring>

#include "core/GameLinkChannel.h"
#include "core/Timer.h"

#pragma warning(push, 0)
#include "jni/jni.h"
#pragma warning(pop)

namespace {
    constexpr double    kPollMs           = 2.0;
    constexpr double    kIdlePollMs       = 50.0;
    constexpr ULONGLONG kResolveRetryMs   = 1000;
    constexpr jint      kMaxMissDelay     = 10;
    constexpr jint      kBlockHitOrdinal  = 1;
    constexpr jint      kHotbarSize       = 9;
    constexpr jint      kLocalFrameSize   = 64;
    constexpr char      kGameThreadName[] = "Client thread";

    using GetCreatedJavaVMsFn = jint(JNICALL*)(JavaVM**, jsize, jsize*);

    struct GameNames {
        const char* minecraftClass;
        const char* containerScreenClass;
        const char* instance;
        const char* missDelay;
        const char* player;
        const char* screen;
        const char* mouseOver;
        const char* inventory;
        const char* currentItem;
        const char* mainInventory;
        const char* stackItem;
        const char* itemIdMethod;
        const char* hitType;
        const char* ingameGui;
        const char* showOverlayMethod;
    };

    constexpr GameNames kKnownNames[] = {
        {"net.minecraft.client.Minecraft", "net.minecraft.client.gui.inventory.GuiContainer", "field_71432_P",
         "field_71429_W", "field_71439_g", "field_71462_r", "field_71476_x", "field_71071_by", "field_70461_c",
         "field_70462_a", "field_151002_e", "func_150891_b", "field_72313_a", "field_71456_v", "func_110326_a"},
        {"net.minecraft.client.Minecraft", "net.minecraft.client.gui.inventory.GuiContainer", "theMinecraft",
         "leftClickCounter", "thePlayer", "currentScreen", "objectMouseOver", "inventory", "currentItem",
         "mainInventory", "item", "getIdFromItem", "typeOfHit", "ingameGUI", "setRecordPlaying"},
        {"ave", "ayl", "S", "ag", "h", "m", "s", "bi", "c", "a", "d", "b", "a", "q", "a"},
    };

    HMODULE g_module = nullptr;

    bool Failed(JNIEnv* env) {
        if (!env->ExceptionCheck()) return false;
        env->ExceptionClear();
        return true;
    }

    bool OwnsForegroundWindow() {
        HWND  foreground = GetForegroundWindow();
        DWORD pid        = 0;
        if (foreground) GetWindowThreadProcessId(foreground, &pid);
        return pid == GetCurrentProcessId();
    }

    struct LazyField {
        jfieldID id      = nullptr;
        bool     missing = false;
    };

    class Session {
    public:
        explicit Session(gamelink::Channel& channel) : channel_(channel) {}

        ~Session() {
            if (!env_) return;
            if (minecraft_)            env_->DeleteGlobalRef(minecraft_);
            if (classClass_)           env_->DeleteGlobalRef(classClass_);
            if (itemClass_)            env_->DeleteGlobalRef(itemClass_);
            if (containerScreenClass_) env_->DeleteGlobalRef(containerScreenClass_);
            vm_->DetachCurrentThread();
        }

        Session(const Session&)            = delete;
        Session& operator=(const Session&) = delete;

        void Run() {
            PreciseTimer timer;
            ULONGLONG    nextResolve = 0;
            SetStatus(gamelink::Status::Waiting);

            while (!ShouldUnload()) {
                if (!minecraft_) {
                    if (!unsupported_ && GetTickCount64() >= nextResolve) {
                        TryResolve();
                        nextResolve = GetTickCount64() + kResolveRetryMs;
                    }
                    timer.SleepMs(kIdlePollMs);
                    continue;
                }
                Poll();
                timer.SleepMs(kPollMs);
            }
        }

    private:
        enum class Resolve { Found, Retry, Unsupported };

        void SetStatus(gamelink::Status status) {
            channel_.status = static_cast<uint32_t>(status);
        }

        bool ShouldUnload() const {
            return channel_.unload || GetTickCount64() - channel_.heartbeat > gamelink::kHeartbeatTimeoutMs;
        }

        void Poll() {
            if (env_->PushLocalFrame(kLocalFrameSize) != JNI_OK) {
                Failed(env_);
                return;
            }
            if (channel_.noHitDelay) ClearMissDelay();
            if (OwnsForegroundWindow()) PublishGameState();
            ShowPendingNotice();
            env_->PopLocalFrame(nullptr);
        }

        void ShowPendingNotice() {
            const uint32_t sequence = channel_.noticeSequence.load(std::memory_order_acquire);
            if (sequence == noticeSeen_ || (sequence & 1u)) return;

            char text[gamelink::kNoticeSize];
            std::memcpy(text, channel_.notice, sizeof(text));
            std::atomic_thread_fence(std::memory_order_acquire);
            if (channel_.noticeSequence.load(std::memory_order_relaxed) != sequence) return;
            noticeSeen_ = sequence;
            text[sizeof(text) - 1] = '\0';
            if (OwnsForegroundWindow()) ShowOverlay(text);
        }

        void ShowOverlay(const char* text) {
            jobject gui = ReadObject(minecraft_, ingameGui_, names_->ingameGui);
            if (!gui || !ResolvedOverlayMethod(gui)) return;
            jstring message = env_->NewStringUTF(text);
            if (Failed(env_) || !message) return;
            env_->CallVoidMethod(gui, overlayMethod_, message, JNI_FALSE);
            Failed(env_);
        }

        bool ResolvedOverlayMethod(jobject gui) {
            if (overlayMethod_ || overlayMissing_) return overlayMethod_ != nullptr;
            overlayMissing_ = true;

            jclass stringClass  = env_->FindClass("java/lang/String");
            jclass booleanClass = env_->FindClass("java/lang/Boolean");
            if (Failed(env_) || !stringClass || !booleanClass) return false;
            const jfieldID primitiveType = env_->GetStaticFieldID(booleanClass, "TYPE", "Ljava/lang/Class;");
            jobject booleanType = primitiveType ? env_->GetStaticObjectField(booleanClass, primitiveType) : nullptr;
            jstring name        = env_->NewStringUTF(names_->showOverlayMethod);
            jobjectArray parameters = env_->NewObjectArray(2, classClass_, nullptr);
            if (Failed(env_) || !booleanType || !name || !parameters) return false;
            env_->SetObjectArrayElement(parameters, 0, stringClass);
            env_->SetObjectArrayElement(parameters, 1, booleanType);
            if (Failed(env_)) return false;

            for (jclass cls = env_->GetObjectClass(gui); cls; cls = env_->GetSuperclass(cls)) {
                jobject method = env_->CallObjectMethod(cls, getDeclaredMethod_, name, parameters);
                if (Failed(env_) || !method) continue;
                overlayMethod_  = env_->FromReflectedMethod(method);
                overlayMissing_ = !overlayMethod_;
                break;
            }
            return overlayMethod_ != nullptr;
        }

        void ClearMissDelay() {
            const jint delay = env_->GetIntField(minecraft_, missDelay_);
            if (delay > 0 && delay <= kMaxMissDelay)
                env_->SetIntField(minecraft_, missDelay_, 0);
        }

        void PublishGameState() {
            jobject    screen      = env_->GetObjectField(minecraft_, screen_);
            const bool inMenu      = screen != nullptr;
            const bool inContainer = inMenu && (!containerScreenClass_ || env_->IsInstanceOf(screen, containerScreenClass_));

            jint heldItem = gamelink::kUnknownItem;
            if (jobject player = env_->GetObjectField(minecraft_, player_)) {
                if (jobject inventory = ReadObject(player, inventory_, names_->inventory))
                    heldItem = HeldItemId(inventory);
            }

            bool lookingAtBlock = false;
            if (jobject hit = env_->GetObjectField(minecraft_, mouseOver_)) {
                if (jobject type = ReadObject(hit, hitType_, names_->hitType)) {
                    lookingAtBlock = env_->CallIntMethod(type, ordinal_) == kBlockHitOrdinal;
                    if (Failed(env_)) lookingAtBlock = false;
                }
            }

            channel_.gamePid        = GetCurrentProcessId();
            channel_.inMenu         = inMenu ? 1u : 0u;
            channel_.inContainer    = inContainer ? 1u : 0u;
            channel_.heldItemId     = heldItem;
            channel_.lookingAtBlock = lookingAtBlock ? 1u : 0u;
            channel_.stateTick      = GetTickCount64();
        }

        jint HeldItemId(jobject inventory) {
            if (!Resolved(currentItem_, inventory, names_->currentItem)) return gamelink::kUnknownItem;
            const jint slot = env_->GetIntField(inventory, currentItem_.id);
            if (slot < 0 || slot >= kHotbarSize) return gamelink::kUnknownItem;

            auto stacks = static_cast<jobjectArray>(ReadObject(inventory, mainInventory_, names_->mainInventory));
            if (!stacks || slot >= env_->GetArrayLength(stacks)) return gamelink::kUnknownItem;
            jobject stack = env_->GetObjectArrayElement(stacks, slot);
            if (Failed(env_)) return gamelink::kUnknownItem;
            if (!stack) return gamelink::kEmptyHand;

            jobject item = ReadObject(stack, stackItem_, names_->stackItem);
            if (!item || !ResolvedItemIdMethod(item)) return gamelink::kUnknownItem;
            const jint id = env_->CallStaticIntMethod(itemClass_, itemIdMethod_, item);
            return Failed(env_) ? gamelink::kUnknownItem : id;
        }

        bool ResolvedItemIdMethod(jobject item) {
            if (itemIdMethod_ || itemIdMissing_) return itemIdMethod_ != nullptr;
            itemIdMissing_ = true;

            jclass itemBase = env_->GetObjectClass(item);
            for (jclass parent = env_->GetSuperclass(itemBase); parent && env_->GetSuperclass(parent);
                 parent = env_->GetSuperclass(itemBase))
                itemBase = parent;

            jstring      name       = env_->NewStringUTF(names_->itemIdMethod);
            jobjectArray parameters = env_->NewObjectArray(1, classClass_, itemBase);
            if (Failed(env_) || !name || !parameters) return false;
            jobject method = env_->CallObjectMethod(itemBase, getDeclaredMethod_, name, parameters);
            if (Failed(env_) || !method) return false;

            itemClass_     = static_cast<jclass>(env_->NewGlobalRef(itemBase));
            itemIdMethod_  = env_->FromReflectedMethod(method);
            itemIdMissing_ = !itemClass_ || !itemIdMethod_;
            return !itemIdMissing_;
        }

        bool Resolved(LazyField& field, jobject owner, const char* name) {
            if (!field.id && !field.missing) {
                field.id      = FindField(env_->GetObjectClass(owner), name);
                field.missing = !field.id;
            }
            return field.id != nullptr;
        }

        jobject ReadObject(jobject owner, LazyField& field, const char* name) {
            return Resolved(field, owner, name) ? env_->GetObjectField(owner, field.id) : nullptr;
        }

        jfieldID FindField(jclass owner, const char* name) {
            jstring fieldName = env_->NewStringUTF(name);
            if (Failed(env_) || !fieldName) return nullptr;
            for (jclass cls = owner; cls; cls = env_->GetSuperclass(cls)) {
                jobject field = env_->CallObjectMethod(cls, getDeclaredField_, fieldName);
                if (!Failed(env_) && field) return env_->FromReflectedField(field);
            }
            return nullptr;
        }

        bool Attach() {
            HMODULE jvm = GetModuleHandleW(L"jvm.dll");
            if (!jvm) return false;
            const auto getVms = reinterpret_cast<GetCreatedJavaVMsFn>(
                reinterpret_cast<void*>(GetProcAddress(jvm, "JNI_GetCreatedJavaVMs")));
            JavaVM* vm    = nullptr;
            jsize   count = 0;
            if (!getVms || getVms(&vm, 1, &count) != JNI_OK || count < 1 || !vm) return false;

            char name[] = "JAAJ Game Link";
            JavaVMAttachArgs args{JNI_VERSION_1_6, name, nullptr};
            if (vm->AttachCurrentThreadAsDaemon(reinterpret_cast<void**>(&env_), &args) != JNI_OK) {
                env_ = nullptr;
                return false;
            }
            vm_ = vm;
            return true;
        }

        bool LoadReflection() {
            jclass classClass = env_->FindClass("java/lang/Class");
            jclass enumClass  = env_->FindClass("java/lang/Enum");
            if (Failed(env_) || !classClass || !enumClass) return false;
            forName_          = env_->GetStaticMethodID(classClass, "forName", "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;");
            getDeclaredField_  = env_->GetMethodID(classClass, "getDeclaredField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;");
            getDeclaredMethod_ = env_->GetMethodID(classClass, "getDeclaredMethod",
                                                   "(Ljava/lang/String;[Ljava/lang/Class;)Ljava/lang/reflect/Method;");
            ordinal_           = env_->GetMethodID(enumClass, "ordinal", "()I");
            classClass_        = static_cast<jclass>(env_->NewGlobalRef(classClass));
            return !Failed(env_) && forName_ && getDeclaredField_ && getDeclaredMethod_ && ordinal_ && classClass_;
        }

        void TryResolve() {
            if (!env_ && !Attach()) return;
            if (env_->PushLocalFrame(kLocalFrameSize) != JNI_OK) {
                Failed(env_);
                return;
            }
            const Resolve result = (classClass_ || LoadReflection()) ? ResolveMinecraft() : Resolve::Retry;
            env_->PopLocalFrame(nullptr);

            if (result == Resolve::Found)
                SetStatus(gamelink::Status::Active);
            else if (result == Resolve::Unsupported) {
                unsupported_ = true;
                SetStatus(gamelink::Status::Unsupported);
            }
        }

        jobject FindGameClassLoader() {
            JNIEnv* env = env_;
            jclass threadClass = env->FindClass("java/lang/Thread");
            jclass mapClass    = env->FindClass("java/util/Map");
            jclass setClass    = env->FindClass("java/util/Set");
            if (Failed(env) || !threadClass || !mapClass || !setClass) return nullptr;

            const jmethodID allThreads = env->GetStaticMethodID(threadClass, "getAllStackTraces", "()Ljava/util/Map;");
            const jmethodID keySet     = env->GetMethodID(mapClass, "keySet", "()Ljava/util/Set;");
            const jmethodID toArray    = env->GetMethodID(setClass, "toArray", "()[Ljava/lang/Object;");
            const jmethodID getName    = env->GetMethodID(threadClass, "getName", "()Ljava/lang/String;");
            const jmethodID getLoader  = env->GetMethodID(threadClass, "getContextClassLoader", "()Ljava/lang/ClassLoader;");
            if (Failed(env)) return nullptr;

            jobject map = env->CallStaticObjectMethod(threadClass, allThreads);
            if (Failed(env) || !map) return nullptr;
            jobject keys = env->CallObjectMethod(map, keySet);
            if (Failed(env) || !keys) return nullptr;
            auto threads = static_cast<jobjectArray>(env->CallObjectMethod(keys, toArray));
            if (Failed(env) || !threads) return nullptr;

            const jsize count = env->GetArrayLength(threads);
            for (jsize i = 0; i < count; ++i) {
                jobject thread = env->GetObjectArrayElement(threads, i);
                auto    name   = thread ? static_cast<jstring>(env->CallObjectMethod(thread, getName)) : nullptr;
                bool    isGame = false;
                if (!Failed(env) && name) {
                    const char* utf = env->GetStringUTFChars(name, nullptr);
                    isGame = utf && std::strcmp(utf, kGameThreadName) == 0;
                    if (utf) env->ReleaseStringUTFChars(name, utf);
                }
                if (name) env->DeleteLocalRef(name);
                if (!isGame) {
                    if (thread) env->DeleteLocalRef(thread);
                    continue;
                }

                jobject loader = env->CallObjectMethod(thread, getLoader);
                return Failed(env) ? nullptr : loader;
            }
            return nullptr;
        }

        jclass LoadGameClass(jobject loader, const char* name) {
            jstring className = env_->NewStringUTF(name);
            if (Failed(env_) || !className) return nullptr;
            auto cls = static_cast<jclass>(env_->CallStaticObjectMethod(classClass_, forName_, className, JNI_FALSE, loader));
            return Failed(env_) ? nullptr : cls;
        }

        Resolve ResolveMinecraft() {
            jobject loader = FindGameClassLoader();
            if (!loader) return Resolve::Retry;

            for (const GameNames& names : kKnownNames) {
                jclass gameClass = LoadGameClass(loader, names.minecraftClass);
                if (!gameClass) continue;

                const jfieldID instance  = FindField(gameClass, names.instance);
                const jfieldID missDelay = FindField(gameClass, names.missDelay);
                const jfieldID player    = FindField(gameClass, names.player);
                const jfieldID screen    = FindField(gameClass, names.screen);
                const jfieldID mouseOver = FindField(gameClass, names.mouseOver);
                if (!instance || !missDelay || !player || !screen || !mouseOver) continue;

                jobject minecraft = env_->GetStaticObjectField(gameClass, instance);
                if (Failed(env_) || !minecraft) return Resolve::Retry;

                minecraft_ = env_->NewGlobalRef(minecraft);
                if (!minecraft_) return Resolve::Retry;
                names_      = &names;
                noticeSeen_ = channel_.noticeSequence.load(std::memory_order_acquire) & ~1u;
                missDelay_  = missDelay;
                player_    = player;
                screen_    = screen;
                mouseOver_ = mouseOver;
                if (jclass containerScreen = LoadGameClass(loader, names.containerScreenClass))
                    containerScreenClass_ = static_cast<jclass>(env_->NewGlobalRef(containerScreen));
                return Resolve::Found;
            }
            return Resolve::Unsupported;
        }

        gamelink::Channel& channel_;
        JavaVM*            vm_                   = nullptr;
        JNIEnv*            env_                  = nullptr;
        jclass             classClass_           = nullptr;
        jmethodID          forName_              = nullptr;
        jmethodID          getDeclaredField_     = nullptr;
        jmethodID          getDeclaredMethod_    = nullptr;
        jmethodID          ordinal_              = nullptr;
        jclass             itemClass_            = nullptr;
        jmethodID          itemIdMethod_         = nullptr;
        bool               itemIdMissing_        = false;
        jclass             containerScreenClass_ = nullptr;
        jobject            minecraft_            = nullptr;
        const GameNames*   names_                = nullptr;
        jfieldID           missDelay_            = nullptr;
        jfieldID           player_               = nullptr;
        jfieldID           screen_               = nullptr;
        jfieldID           mouseOver_            = nullptr;
        LazyField          inventory_;
        LazyField          currentItem_;
        LazyField          mainInventory_;
        LazyField          stackItem_;
        LazyField          hitType_;
        LazyField          ingameGui_;
        jmethodID          overlayMethod_        = nullptr;
        bool               overlayMissing_       = false;
        uint32_t           noticeSeen_           = 0;
        bool               unsupported_          = false;
    };

    void RunWithChannel() {
        HANDLE mapping = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, gamelink::kMappingName);
        if (!mapping) return;
        void* view = MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(gamelink::Channel));
        if (view) {
            {
                Session session(*static_cast<gamelink::Channel*>(view));
                session.Run();
            }
            UnmapViewOfFile(view);
        }
        CloseHandle(mapping);
    }

    DWORD WINAPI Worker(LPVOID) {
        HANDLE marker = CreateMutexW(nullptr, FALSE, gamelink::MarkerName(GetCurrentProcessId()).c_str());
        const bool alreadyRunning = GetLastError() == ERROR_ALREADY_EXISTS;
        if (marker && !alreadyRunning) RunWithChannel();
        if (marker) CloseHandle(marker);
        FreeLibraryAndExitThread(g_module, 0);
    }
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    g_module = instance;
    DisableThreadLibraryCalls(instance);
    HANDLE worker = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
    if (!worker) return FALSE;
    CloseHandle(worker);
    return TRUE;
}
