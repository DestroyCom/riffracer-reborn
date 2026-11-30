# Riff Racer Reborn

Serveur communautaire pour [Riff Racer](https://store.steampowered.com/app/351990), à héberger sur ton propre serveur avec Docker.

Depuis la fermeture des serveurs officiels, le jeu refuse de convertir une musique en piste sans réponse du serveur. Ce serveur répond à la place de l'ancien backend Parse. Il reprend le comportement de [riffapi-local](https://github.com/rebane2001/riffapi-local) (rebane2001), réécrit en TypeScript pour pouvoir évoluer ensuite (classements, pistes partagées...).

> L'analyse de la musique et la génération du circuit se font dans le jeu. Aucun fichier audio ne passe par ce serveur.

Projet communautaire non officiel, sans lien avec l'éditeur de Riff Racer.

## Organisation du dépôt

| Dossier | Contenu |
|---|---|
| [`server/`](server) | Le serveur à héberger (TypeScript) : API du jeu et site web, découpés en modules |
| [`mods/`](mods) | Les mods qui tournent dans le jeu (à venir : sources de musique comme Jellyfin) |
| [`docs/`](docs) | [Architecture](docs/architecture.md) et comment ajouter un module ou un mod |

## Héberger le serveur

L'image est publiée automatiquement sur GitHub Container Registry, pour `amd64` et `arm64` (Raspberry Pi, serveurs ARM) :

```
ghcr.io/destroycom/riffracer-reborn:latest
```

Avec Docker Compose, il suffit du fichier [`docker-compose.yml`](docker-compose.yml) :

```bash
curl -O https://raw.githubusercontent.com/DestroyCom/riffracer-reborn/main/docker-compose.yml
docker compose up -d
```

Ou sans Compose :

```bash
docker run -d --name riffracer-reborn --restart unless-stopped -p 5144:5144 ghcr.io/destroycom/riffracer-reborn:latest
```

Mise à jour : `docker compose pull && docker compose up -d`.

### Tags disponibles

| Tag | Contenu |
|---|---|
| `latest` | Dernière version de la branche `main` |
| `1.2.3`, `1.2`, `1` | Versions publiées (tags git `v1.2.3`) |
| `sha-xxxxxxx` | Un commit précis |

### Construire l'image soi-même

```bash
git clone https://github.com/DestroyCom/riffracer-reborn
cd riffracer-reborn
docker compose -f docker-compose.yml -f docker-compose.build.yml up -d --build
```

Vérification :

```bash
curl http://localhost:5144/classes/Configuration
```

### Variables d'environnement

| Variable | Défaut | Rôle |
|---|---|---|
| `PORT` | `5144` | Port d'écoute |
| `NEWS_TITLE` | `Riff Racer Reborn` | Titre de l'actu affichée dans le menu |
| `NEWS_MESSAGE` | `Connecte au serveur Riff Racer Reborn.` | Texte de l'actu (`\n` pour un retour à la ligne, éviter les accents) |
| `PLAYER_NAME` | `RiffRacerReborn` | Nom du profil renvoyé au jeu |
| `TRACK_CONVERSION_COST` | `300` | Coût en pièces d'une conversion |
| `LOG_LEVEL` | `info` | `debug`, `info`, `warn`... |
| `LOG_BODIES` | `false` | `true` pour journaliser le contenu des requêtes du jeu |
| `PUBLIC_URL` | *(vide)* | Adresse proposée par la page web pour le DLL (sinon, celle de la page) |

Les requêtes que le serveur ne sait pas encore traiter sont journalisées (`route non gérée`). C'est utile pour découvrir ce que le jeu envoie.

### Reverse proxy : rester en HTTP

Le client réseau du jeu (.NET Framework 4.5, 2015) gère mal le TLS moderne. **Expose le serveur en HTTP simple**, sans redirection automatique vers HTTPS :

- **Caddy** : `http://riff.example.com { reverse_proxy riffracer-reborn:5144 }` (le préfixe `http://` désactive le HTTPS automatique)
- **Traefik** : un routeur sur l'entrypoint `web` (port 80), sans middleware `redirectscheme`
- **Sans reverse proxy** : `http://ton-ip:5144` fonctionne directement

## Faire pointer le jeu vers ton serveur

Le jeu lit l'adresse du serveur dans `ParseOctane.dll`. Il faut donc que chaque joueur modifie ce fichier.

### Pour les joueurs : la page web

Ouvre l'adresse du serveur dans un navigateur (par exemple `http://riff.example.com`). La page explique où trouver `ParseOctane.dll`, et le joueur y dépose le sien pour récupérer la version modifiée. **La modification se fait dans le navigateur** : le fichier n'est jamais envoyé au serveur, et le site ne distribue aucun fichier du jeu.

L'adresse proposée est celle utilisée pour ouvrir la page, en `http://`. Pour en imposer une autre, renseigne `PUBLIC_URL` dans `docker-compose.yml`.

### En ligne de commande

```bash
npm install
npm run patch-dll -- "C:/.../Riff Racer/ParseOctane.dll" http://riff.example.com
```

### Contraintes sur l'adresse

- **31 caractères maximum**, `http://` compris (place disponible dans le DLL) ;
- pas de chemin ni de `/` final : `http://hote` ou `http://hote:port`.

Le DLL d'origine, les versions hobune et riffapi-local, ainsi qu'un DLL déjà modifié sont reconnus. Une vérification des fichiers par Steam remet le DLL d'origine : il faut alors refaire la manipulation.

## Développement

```bash
npm install        # à la racine : installe tous les paquets (workspaces npm)
npm run dev        # serveur avec rechargement automatique
npm test           # tests (RIFF_DLL=/chemin/ParseOctane.dll pour tester aussi le vrai DLL)
npm run typecheck
```

À chaque push sur `main`, GitHub Actions lance les tests puis publie l'image ([`.github/workflows/docker.yml`](.github/workflows/docker.yml)). Pour publier une version : `git tag v1.0.0 && git push --tags`.

Pour ajouter une fonctionnalité au serveur ou un mod au jeu, voir [docs/architecture.md](docs/architecture.md).

Ne versionne jamais les fichiers du jeu (`*.dll` est dans `.gitignore`).

## Licence

[GPL-3.0](LICENSE).

## Remerciements

- [rebane2001/riffapi-local](https://github.com/rebane2001/riffapi-local) (domaine public) pour les réponses de base du protocole.
- [riffapi.hobune.stream](https://riffapi.hobune.stream/) pour avoir maintenu le jeu en vie.
