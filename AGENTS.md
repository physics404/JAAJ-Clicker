# JAAJ Clicker

Autoclicker for Minecraft, built for the **Pit Classic** server (Minecraft 1.8.9, which allows autoclickers and hit delay fixes). The menu and the clicking are external: a standalone Windows process that sends clicks to the game window from the outside. The only part that runs inside the game is the **payload**, a small DLL injected into `javaw.exe`. It removes the hit delay and reads game state: open screen, held item, crosshair target.

## Stack

- C++20, Win32 API, MSVC (Visual Studio 2022 Build Tools), CMake
- UI: Dear ImGui **1.93 WIP** (vendored in `external/imgui/`), Win32 + DirectX 11 backends
- `external/stb_image.h` decodes the logo PNG embedded in the exe
- `external/jni/`: JNI headers from OpenJDK 8 (the launcher's `jre-legacy` has no headers, and no JDK is installed)
- Static CRT (`/MT`): the output is a single self-contained `.exe`. The payload DLL is built first and embedded in it as a resource.

## Build

CMake from the Build Tools is not on `PATH`:

```powershell
$cmake = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -G "Visual Studio 17 2022" -A x64   # first time only
& $cmake --build build --config Release
```

Output: `build/Release/JAAJ Clicker.exe`. The build must stay at **zero warnings** (`/W4 /permissive-`). The payload goes to `build/payload/<Config>/JAAJPayload.dll`. `app.rc` finds it through the exe's include path, and `add_dependencies` builds it first.

If linking fails with `LNK1104`, the app is still running and Windows locks the exe. Ask the user before closing it. To check that the code compiles while it runs, build into a scratch folder (`-B <scratch>\build`). MSBuild then warns `MSB8029` because the folder is under `%TEMP%`. That warning comes from the location, not from the code.

## Layout

```
src/
  main.cpp            Window, D3D11 device, ImGui loop, thread startup and shutdown
  core/State.*        Settings (mutex-guarded) + runtime atomics shared across threads
  core/Clicker.*      One thread per mouse button: timing loop, PostMessage clicks, hold on blocks
  core/Input.*        Low-level keyboard/mouse hooks thread, column keys, key binding, hook watchdog
  core/Target.*       Minecraft window detection, ObserveGame (game link first, cursor heuristic as fallback)
  core/Jitter.*       Bounded aim jitter via SendInput relative moves
  core/Timer.h        QPC clock (NowMs) + high-resolution waitable timer (SleepUntil)
  core/Items.h        Right click item categories: labels and item id → category (1.8.9 numeric ids)
  core/GameLink.*     Exe side of the payload: finds Minecraft processes, extracts and injects it, reads its live state
  core/GameLinkChannel.h  Shared memory layout and names used by both the exe and the payload
  payload/Payload.cpp The DLL injected into javaw.exe (JNI)
  config/Config.*     config.ini next to the exe (GetPrivateProfile*/WritePrivateProfile*)
  ui/Gui.*            The whole UI: header, two columns, custom slider/key/item widgets
  ui/Theme.*          Colors from the logo, Segoe UI fonts, style
resources/            app.rc (icon, embedded logo PNG, embedded payload DLL, version info), resource.h
assets/               logo.png (cropped, used by the UI), logo.ico, logo_original.png
external/             Third-party code. Do not modify.
```

## How it works

- **Threads**: UI thread, hooks thread (owns a message loop, required by low-level hooks), two `Clicker` threads (left, right), and the game link thread. They share state through `state::` atomics and `state::GetSettings()/SetSettings()/UpdateSettings()`.
- **Clicking**: `PostMessageW(WM_xBUTTONDOWN/UP)` to the foreground Minecraft window (class `LWJGL` for 1.8, `GLFW30` for newer). Posted messages do not go through the low-level hooks and do not change `GetAsyncKeyState`, so the physical button state stays readable.
- **Activation**: there is no master switch. A column clicks while its checkbox is on, its physical button is held (hook state, cross-checked with `GetAsyncKeyState`, skipped when mouse buttons are swapped), and Minecraft is in the foreground. Each column key toggles that column's checkbox. Right clicks never fire in menus.
- **Injected input is ignored**: both hooks drop events flagged `LLMHF_INJECTED`/`LLKHF_INJECTED`. This keeps the Jitter `SendInput` moves and any other injected input from touching held state or column keys. Keep this filter if you add input handling.
- **Jitter**: moves the cursor to a random offset within ±strength of its origin before each click, and moves it back to the origin when clicking stops.
- **In-game vs menu** (`ObserveGame`/`IsInGame`): the game link's `currentScreen != null` when its state is live. Otherwise, a heuristic: in game, the cursor is hidden or replaced by LWJGL's transparent cursor, or clipped to the window. In menus, column keys are ignored and right clicks stop. Left clicks continue only when `Inventory` is on and the screen is a container (`inContainer`: the screen is an instance of `GuiContainer`, vanilla `ayl`, which covers the player inventory, chests, furnaces and other container screens). Chat, pause and other screens never click. Without a live game link, every menu counts as a container, because the heuristic cannot tell them apart.
- **Item filter** (right column, `Items`): the payload publishes the numeric id of the held item (`-1` unknown, `0` empty hand). `items::Categorize` maps it to Blocks (ids 1-255), Rod (346), Projectiles (snowball 332, egg 344) or Buckets (325-327). With the filter on, right clicks fire only when the category is selected in `itemMask`. Without a live game link, the held item is unknown, so a filtered right click never fires. To add a category, extend `items::Category`, `kCategories` and `Categorize`. The config mask bound follows `kCategoryCount`.
- **Allow Breaking Blocks** (left column, off by default): when the crosshair targets a block (`objectMouseOver.typeOfHit == BLOCK`, game link only), the clicker posts one `WM_LBUTTONDOWN` and stops clicking. The game then sees a held button and mines. When the target becomes an entity or the air, clicking resumes at once. The physical release sends the real `WM_LBUTTONUP`.
- **Timing**: absolute deadlines (`next += interval`) with a random CPS in [min, max] per click and a random hold ratio. Waits are sliced into chunks of at most 5 ms, so releasing the button stops clicking quickly. Values are decimals with one digit (`limits::kValueStep`, `limits::Snap`): sliders move by whole numbers, and clicking the value on the right of a slider opens a popup to type an exact value such as 20.5.
- **Measured CPS**: each `Clicker` keeps the times of the clicks it posted during the last second and publishes `(n - 1) / span` to `state::leftMeasuredCps`/`rightMeasuredCps`. The column header shows it, green while clicking. It counts the clicks sent, not the clicks the game registers.
- **Hook watchdog**: every second, `GetLastInputInfo` is compared with the last hook callback. If the hooks have missed input for more than 2 s, they are reinstalled.
- **Game link**:
  - Exe side (`core/GameLink.cpp`): every 500 ms, it finds processes that own an `LWJGL` window. If one has no marker mutex `Local\JAAJClicker_GameLink_<pid>`, it extracts the payload to `%TEMP%\JAAJ Clicker\JAAJPayload-<hash>.dll` and injects it with `CreateRemoteThread(LoadLibraryW)`. This happens whatever the settings are. Only 64-bit Java is supported. A failed injection is retried after 10 s.
  - Payload side (`payload/Payload.cpp`): it attaches to the JVM as a daemon thread. It gets the game class loader from the `Client thread` context class loader, so it also works under LaunchWrapper (OptiFine, Forge). It finds fields by reflection (`getDeclaredField`, walking up superclasses), so field types are not needed. `kKnownNames` tries Forge SRG, then MCP, then vanilla 1.8.9. The vanilla names were checked against the 1.8.9 jar: `ave` with static `S`, `ag` (miss delay), `h` (player), `m` (screen), `s` (mouse over); `wn.bi` (inventory); `wm.c` (current item) and `wm.a` (main inventory); `zx.d` (stack item); static `zw.b(Item)` (getIdFromItem, found with `getDeclaredMethod` on the topmost Item class); `auh.a` (hit type, ordinal 1 = BLOCK); `ayl` (GuiContainer, the class `inContainer` checks).
  - Every 2 ms, the payload:
    - sets the miss delay to 0 when No Hit Delay is on and the delay is between 1 and 10 (a missed click sets it to 10; menus set 10000, which is never touched);
    - publishes the game state when its process owns the foreground window.
  - Exe ↔ payload: named shared memory `Local\JAAJClicker_GameLink` (`gamelink::Channel`). It carries:
    - from the exe: the `noHitDelay` and `unload` flags, and a heartbeat;
    - from the payload: a status (shown in the No Hit Delay and Allow Breaking Blocks tooltips) and the game state (`gamePid`, `inMenu`, `inContainer`, `heldItemId`, `lookingAtBlock`, `stateTick`).

    `gamelink::LiveState` trusts the game state only if `gamePid` matches the window and `stateTick` is less than 250 ms old. The payload unloads itself (`FreeLibraryAndExitThread`) when the exe exits or the heartbeat is older than 15 s.
- **Config**: saved automatically when a setting changes (after the mouse is released) and on exit. `NoHitDelay` is in `[General]`. An old `[Left] NoHitDelay` is migrated. CPS and jitter strength are written with one decimal (`%.1f`), and whole numbers from older configs still load. The obsolete keys `[General] ToggleKey` and `[Right] Slots`/`SlotMask` are deleted.
- **Adding a setting**: add the field to `Settings` (`State.h`, with bounds in `limits::` if numeric), read it with clamping in `config::Load` and write it in `config::Save`, then add the widget in `Gui.cpp`. Key bindings are not in `Settings`: they are separate `state::` atomics written by the hooks thread.

## Conventions

- **No comments in the code.** Use clear names instead. Do not add comments, including in CMake and `.rc` files.
- **English only**: UI text, identifiers, error messages. Key names come from the English table in `input::KeyName`, not from the OS keyboard layout.
- LF line endings, UTF-8 without BOM. Sources are compiled with `/utf-8`. Non-ASCII UI glyphs such as `–` are fine.
- Every pixel size in the UI goes through `S(x)` (DPI scaling). Colors come from `theme::`.
- The window height follows the content: `gui::Render()` returns the height and `main.cpp` resizes the window.
- One instance at a time (named mutex). Launching a second copy only focuses the first one.
- `README.md` is for players: short, simple, no technical details. Update its feature list when a feature is added, changed or removed.

## ImGui 1.93 API notes

- `ImGui::PushFont(font, size)` requires a size argument. Pass `0.0f` to keep the current size.
- Textures: `ImGui::Image(ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(srv))), size)`.
- Fonts load glyphs on demand. No glyph ranges are needed.

## UI spec (keep it minimal)

Horizontal window, about 640 px wide. Logo at the top left, and the No Hit Delay checkbox on the right (on by default). Below it, two columns:

- **LEFT CLICK**: measured CPS + enable checkbox, CPS range slider, Jitter checkbox + strength slider, Inventory checkbox with Allow Breaking Blocks right-aligned on the same row, Key (column toggle)
- **RIGHT CLICK**: measured CPS + enable checkbox, CPS range slider, Items checkbox, one toggle button per item category (Blocks, Rod, Projectiles, Buckets), Key

Both columns have the same number of rows, so the Key rows line up. `InlineToggle` draws a right-aligned label + checkbox on the current row.

Values next to sliders: click to type an exact value (one decimal), Enter applies and closes. A CPS range is sorted so min ≤ max.

Key buttons: click, then press a key. Esc cancels, and Delete or Backspace sets the key to None. A key can only be bound to one column.

## Testing

There are no automated tests. Clicks can only be validated in Minecraft by the user. To check the UI, launch the exe, capture the window (PowerShell + `System.Drawing`, `DwmGetWindowAttribute` with `DWMWA_EXTENDED_FRAME_BOUNDS`, then `CopyFromScreen`), and close it with `CloseMainWindow()` so the config is saved cleanly. Do not overwrite the user's `build/Release/config.ini`: run a copy of the exe from a scratch folder. The single-instance mutex means the copy cannot start while the user's clicker runs.

The game link can be checked without the user. Start vanilla 1.8.9 offline with the launcher's `jre-legacy` `javaw.exe`:
- classpath and natives from `%APPDATA%\.minecraft\versions\1.8.9\1.8.9.json`;
- `--accessToken 0` and a scratch `--gameDir`.

Then read `Local\JAAJClicker_GameLink` (status 2 = Active) and the `JAAJPayload-*.dll` entry in the javaw module list. On the title screen with the game in the foreground, `inMenu` is 1 and `heldItemId` is -1. The held item and block values need a world, so the user checks those in game. Do not launch a test game while the user plays: it steals the foreground.

Test instances often ignore `CloseMainWindow()` and stay alive without a window. When done, kill the `javaw` processes whose `--gameDir` is the scratch folder, and never the user's.

## Known limits

- Without a live game link, the Items filter blocks every right click, and Allow Breaking Blocks does nothing.
- Jitter amplitude depends on the Windows "Enhance pointer precision" setting.
- The payload supports 1.8.9 vanilla, OptiFine and Forge only. Other versions or clients with their own mappings (Lunar, Badlion) report "not supported". Antivirus software may flag the injection.
