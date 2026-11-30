# Mods du jeu

Ce dossier accueillera le code qui tourne **dans le jeu**, sur le PC du joueur : des DLL en C++ que l'on pose à côté de `Game.exe`.

Il n'y en a pas encore. Le premier prévu est un mod « sources de musique » : il ajoute à l'explorateur de fichiers du jeu un lecteur virtuel alimenté par le serveur (bibliothèque Jellyfin, puis d'autres sources).

Avant d'en ajouter un, lire [docs/architecture.md](../docs/architecture.md), en particulier la section « Mods du jeu ».

Organisation prévue :

```
mods/
└── <nom-du-mod>/
    ├── README.md       à quoi il sert, comment l'installer et le désinstaller
    ├── src/            code C++
    └── CMakeLists.txt  compilation (Windows 32 bits, compilable aussi depuis Linux avec MinGW)
```
