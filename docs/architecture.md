# Architecture

## Vue d'ensemble

```
                 ┌──────────────────────────── PC du joueur ───────────────────────────┐
                 │                                                                     │
                 │  Riff Racer (Game.exe)                                              │
                 │   ├── ParseOctane.dll  ──── API du jeu (HTTP) ─────────┐            │
                 │   └── mods/ (futur)    ──── API des mods (HTTP) ───────┤            │
                 │                                                        │            │
                 └────────────────────────────────────────────────────────┼────────────┘
                                                                          ▼
                                                   ┌──────── server/ (Docker) ────────┐
                 Navigateur ── page web ─────────► │  modules : parse, web, ...       │
                                                   └──────────────────────────────────┘
```

| Dossier | Rôle | Langage |
|---|---|---|
| `server/` | Le serveur à héberger : API du jeu, site web, et à terme les fonctionnalités des mods | TypeScript (Node 22, Fastify) |
| `mods/` | Le code qui tourne **dans le jeu**, sur le PC du joueur (DLL) | C++ (le jeu est un exécutable Windows 32 bits) |
| `docs/` | Documentation | Markdown |

## Le serveur : un système de modules

Le serveur est découpé en **modules** (`server/src/<module>/index.ts`). Chaque module déclare ses routes et peut lire sa propre section de configuration.

| Module | Rôle |
|---|---|
| `parse` | Répond au jeu à la place des anciens serveurs officiels (API Parse) |
| `web` | Page pour générer son `ParseOctane.dll` |

### Ajouter un module

1. Créer `server/src/<nom>/index.ts` :
   ```ts
   import type { ServerModule } from "../module.js";

   export const monModule: ServerModule = {
     name: "mon-module",
     enabled: (config) => Boolean(config.monModule.url), // optionnel
     register(app, config) {
       app.get("/mon-module/status", async () => ({ ok: true }));
     },
   };
   ```
2. Ajouter sa configuration dans `server/src/config.ts` (lue depuis les variables d'environnement).
3. L'ajouter à la liste de `server/src/modules.ts`.
4. Documenter ses variables dans le README et `docker-compose.yml`.
5. Ajouter des tests dans `server/test/`.

Règle : **un module ne dépend jamais d'un autre module.** Ce qui est partagé va à la racine de `server/src/`.

## Mods du jeu : sources de musique (prévu)

Objectif : choisir dans le jeu une musique qui ne se trouve pas sur le PC (bibliothèque Jellyfin, YouTube, etc.), sans rien installer d'autre que le mod.

### Principe retenu

Le jeu sait lister des dossiers et ouvrir des fichiers audio (MP3, OGG, FLAC, WAV) avec son propre explorateur. Un mod (DLL chargée par le jeu) ajoute un lecteur virtuel dans cet explorateur. Quand le joueur choisit un morceau, le mod le télécharge dans un cache local, puis le jeu l'analyse normalement.

Pour que chaque nouvelle source ne demande **pas** de toucher au C++, le travail est réparti ainsi :

- **Le mod (C++, `mods/`)** reste simple et générique. Il demande au serveur la liste des dossiers et des morceaux, télécharge le fichier choisi et le donne au jeu. Il ne sait pas d'où vient la musique.
- **Le serveur (TypeScript)** fait le travail propre à chaque source : se connecter à Jellyfin, chercher sur YouTube, convertir en MP3... Chaque source est un module du serveur.

```
Jeu ─► mod (DLL) ─► GET /music/...  ─► serveur ─► module « jellyfin »
                                              └─► module « youtube »
                                              └─► ...
```

Ajouter une source de musique revient donc à écrire un module TypeScript qui implémente une interface commune, à définir avec la première source :
- lister le contenu d'un dossier (artistes, albums, playlists, résultats de recherche...) ;
- fournir le fichier audio d'un morceau, dans un format que le jeu sait lire.

Points à garder en tête :
- **Identifiants** : les accès aux services (clé d'API Jellyfin, etc.) restent sur le serveur et ne sont jamais envoyés au jeu.
- **Droits** : une source doit respecter les conditions d'utilisation du service. Pour YouTube en particulier, c'est à vérifier avant d'implémenter quoi que ce soit.
- **Chargement du mod** : le jeu charge `XINPUT1_3.dll` depuis son propre dossier en priorité. Une DLL de ce nom, posée à côté de `Game.exe`, sera donc chargée automatiquement et transmettra les appels manette à la vraie DLL de Windows. Une vérification des fichiers par Steam ne la supprime pas, puisqu'elle ne fait pas partie du jeu.

## Contraintes du jeu à connaître

- **Adresse du serveur dans `ParseOctane.dll`** : 31 caractères maximum, en `http://`. Voir `server/src/web/public/patch-dll.js`.
- **Client réseau du jeu** : .NET Framework 4.5 (2015). Il gère mal le HTTPS moderne : le serveur doit rester joignable en HTTP simple.
- **Ne jamais versionner de fichiers du jeu** (`*.dll`, `Game.exe`...) : ils appartiennent à leur éditeur.
