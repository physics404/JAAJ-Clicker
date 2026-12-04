<p align="center">
  <img src="assets/logo.png" alt="JAAJ Clicker" width="280">
</p>

# JAAJ Clicker

An autoclicker for Minecraft 1.8.9, made for the **Pit Classic** server, which allows autoclickers and hit delay fixes.

It is a single `.exe` for Windows. There is nothing to install and no mod to add to your launcher.

## Features

- **Left and right click**, each with its own CPS range. Values can be decimals, such as 20.5.
- **Humanize**: makes the rhythm feel alive, with slow waves and small irregularities instead of a robotic beat. From Off (steady) to Max.
- **Spikes** (left click): short bursts faster than your max CPS, like a player speeding up for a moment. Off by default.
- **No gaps**: clicks never get slower than your min CPS, so you never leave an opening.
- **No Hit Delay**: removes the 1.8 delay after a missed hit. It is always on, there is nothing to set.
- **Jitter**: small random aim movements while clicking.
- **Inventory**: keeps left clicking in inventories and chests, with its own CPS, but never in the chat or the pause menu.
- **Allow Breaking Blocks**: holds the click instead of spamming when you aim at a block.
- **Items**: pick items to make a click work only while you hold them. Left: swords, axes or empty hand. Right: blocks, fishing rod or projectiles. Nothing picked: any item works.
- **Rod**: the fishing rod gets its own, slower CPS.
- **Safe items**: right click never spams bows, food, potions, buckets or ender pearls.
- **Profiles**: save your own settings under a name, then switch between them from the menu or with a key.
- **Measured CPS**: shows the clicks really sent during the last second.
- **Click test**: open Click Test at the bottom of the window and hold a mouse button on it to see your rhythm as a graph, without Minecraft.
- **Keys**: one key per column turns it on or off. A message above your hotbar shows the change in game.
- **Link indicator**: shows at a glance if the clicker is connected to the game.

## How to use

1. Start Minecraft 1.8.9.
2. Start `JAAJ Clicker.exe`.
3. Hold the left or right mouse button in game. The clicker clicks while the button is held.

To type an exact value, double-click a slider (or click the number next to it), type it, then press Enter.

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

- No Hit Delay, Inventory, Items, Allow Breaking Blocks and the in-game messages need a small DLL loaded into the game. The clicker loads it by itself. Your antivirus may warn about it.
- Supported: Minecraft 1.8.9 vanilla, OptiFine and Forge, with 64-bit Java. Clients such as Lunar or Badlion are not supported.
- Use it only on servers that allow autoclickers.

## License

© wheezaa. All rights reserved.

The code and the logos (`assets/`) are original work by the author. They may not be copied, modified or shared without permission.

Third-party code in `external/` keeps its own license:

- [Dear ImGui](https://github.com/ocornut/imgui): MIT
- [stb_image](https://github.com/nothings/stb): MIT or public domain
- JNI headers from OpenJDK 8: GPLv2 with the Classpath exception
