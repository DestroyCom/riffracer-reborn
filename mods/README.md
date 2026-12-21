# Game mods

This directory contains the code that runs **inside the game**, on the player PC: C++ DLLs placed next to `Game.exe`.

| Mod | Status | Description |
|---|---|---|
| [`music/`](music) | Experimental | Drive in the in-game file browser (Jellyfin, shared music, YouTube); game server list and offline play without patching `ParseOctane.dll` |

The design is described in [docs/architecture.md](../docs/architecture.md), section "Game mods".

Layout:

```
mods/
└── <mod-name>/
    ├── README.md       purpose, installation, uninstallation
    ├── src/            C++ source code
    └── CMakeLists.txt  build (32-bit Windows, also buildable from Linux with MinGW)
```
