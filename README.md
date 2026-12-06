<p align="center">
  <img src="assets/logo.png" alt="JAAJ Clicker" width="280">
</p>

<p align="center"><b>English</b> · <a href="README.fr.md">Français</a></p>

# JAAJ Clicker

An autoclicker for Minecraft 1.8.9, made for the **Pit Classic** server, which allows autoclickers and hit delay fixes.

It is a single `.exe` for Windows. There is nothing to install and no mod to add to your launcher.

## Features

- **Left and right click**, each with its own CPS range. Values can be decimals, such as 20.5.
- **Spikes** (left click): short bursts of faster clicks. Click Spikes to open its page, then pick a style (Light, Combo, Aggressive) or open Fine-tune: how fast (a few CPS above your max, or an exact CPS), how long, how smooth, how often and the pause between bursts. A preview shows a simulated fight with your settings.
- **Spike triggers**: choose what starts a burst:
  - **Random**, optionally only while you aim at a player;
  - **Opener**, as soon as you aim at a player;
  - **Hit reset**, right when the player you hit can take damage again;
  - **Counter**, right after you get hit.
- **No gaps**: clicks never get slower than your min CPS, so you never leave an opening.
- **No Hit Delay**: removes the 1.8 delay after a missed hit. It is always on, there is nothing to set.
- **Jitter**, **Inventory** and **Break blocks** (under More in the left click card):
  - **Jitter**: small random aim movements while clicking;
  - **Inventory**: keeps left clicking in inventories and chests, with its own CPS, but never in the chat or the pause menu;
  - **Break blocks**: holds the click instead of spamming when you aim at a block.
- **Items**: pick items to make a click work only while you hold them. Left: swords, axes or empty hand. Right: blocks, fishing rod or projectiles. Nothing picked: any item works.
- **Rod**: pick the Rod item on the right click to give the fishing rod its own, slower CPS.
- **Safe items**: right click never spams bows, food, potions, buckets or ender pearls.
- **Profiles**: save your own settings under a name, then switch between them from the menu at the top or with a key.
- **Share profiles**: the Share button gives a code you can send to a friend. They paste it in Import, on the Settings tab.
- **Live CPS**: each card shows the clicks really sent during the last second.
- **Arena**: hold a mouse button on the click test to see your clicks as a graph, without Minecraft. A simulated player takes your hits: bursts show in orange, hits in green. Next to it, Fight stats show your real fights in Minecraft: hits, hit rate, time between hits, best combo and your latency, measured on your first hits.
- **Keys**: one key per column turns it on or off, and one key switches to the next profile. Set them on the Settings tab. A key can only do one thing.
- **English or French**: pick the language on the Settings tab.
- **Game link**: the top bar shows if the clicker is connected to the game. Click it to see what to do when it is not.

## How to use

1. Start Minecraft 1.8.9.
2. Start `JAAJ Clicker.exe`.
3. Hold the left or right mouse button in game. The clicker clicks while the button is held.

To type an exact value, click the number next to a slider (or double-click the slider), type it, then press Enter.

Settings are saved automatically in `config.ini`, next to the exe. With a profile selected, every change goes into that profile.

## Build

You need Visual Studio 2022 Build Tools with the C++ workload.

```powershell
$cmake = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -G "Visual Studio 17 2022" -A x64
& $cmake --build build --config Release
```

The program is created at `build/Release/JAAJ Clicker.exe`.

## Good to know

- No Hit Delay, Inventory, Items, Break blocks, the spike triggers and Fight stats need a small DLL loaded into the game. The clicker loads it by itself. Your antivirus may warn about it.
- After updating the clicker, restart Minecraft so the game gets the new DLL.
- Supported: Minecraft 1.8.9 vanilla, OptiFine and Forge, with 64-bit Java. Clients such as Lunar or Badlion are not supported.
- Use it only on servers that allow autoclickers.

## License

© wheezaa. All rights reserved.

The code and the logos (`assets/`, except `assets/fonts/`) are original work by the author. They may not be copied, modified or shared without permission.

Third-party code in `external/` keeps its own license:

- [Dear ImGui](https://github.com/ocornut/imgui): MIT
- [stb_image](https://github.com/nothings/stb): MIT or public domain
- JNI headers from OpenJDK 8: GPLv2 with the Classpath exception

The [Nunito](https://github.com/googlefonts/nunito) font in `assets/fonts/` is under the SIL Open Font License 1.1 (`assets/fonts/OFL.txt`).
