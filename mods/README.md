# Game mods

This directory contains the code that runs **inside the game**, on the player PC: C++ DLLs placed next to `Game.exe`.

No mod is available yet. The first planned mod adds music sources to the in-game file browser, as a virtual drive fed by the server (Jellyfin library, then other sources such as YouTube).

The design is described in [docs/architecture.md](../docs/architecture.md), section "Game mods".

Planned layout:

```
mods/
└── <mod-name>/
    ├── README.md       purpose, installation, uninstallation
    ├── src/            C++ source code
    └── CMakeLists.txt  build (32-bit Windows, also buildable from Linux with MinGW)
```
