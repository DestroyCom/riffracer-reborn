# Brief design : Riff Racer Reborn

## Contexte du projet

**Riff Racer** est un jeu de course sorti en 2015 sur PC (Steam). Son principe : tu choisis une musique de ton ordinateur, le jeu l'analyse et génère un circuit qui suit le rythme. Les virages, les sauts et la vitesse collent à la musique.

Les serveurs officiels du jeu ont fermé, et le serveur communautaire qui avait pris le relais est en panne. Sans serveur, le jeu refuse de générer de nouveaux circuits : il est donc quasiment injouable.

**Riff Racer Reborn** est un projet communautaire, non officiel et open source, qui fait revivre le jeu :
- un serveur que n'importe qui peut héberger (image Docker) et qui répond au jeu à la place des serveurs officiels ;
- un site web, servi par ce même serveur, qui aide les joueurs à connecter leur jeu ;
- à terme : un mod pour jouer avec sa bibliothèque musicale Jellyfin, puis des classements et des circuits partagés.

**Public** : des joueurs PC qui retombent sur un jeu qu'ils aimaient, souvent via Steam ou un forum. Ils ne sont pas forcément techniques : ils ne savent pas ce qu'est un DLL ni un serveur. Ils sont francophones pour commencer (prévoir que les textes puissent être traduits en anglais plus tard).

## Identité visuelle

- **Ton** : chaleureux, direct, un peu fun. On tutoie. On parle à des joueurs, pas à des développeurs.
- **Ambiance** : musique et vitesse. Le jeu tire ses circuits de la musique : ondes sonores, rythme, routes qui ondulent, néons de nuit sont de bonnes pistes, sans être obligatoires.
- **À éviter absolument** : reprendre le logo, les visuels, les personnages ou la charte graphique officiels de Riff Racer. C'est un projet communautaire non officiel : il doit avoir sa propre identité et ne jamais laisser croire qu'il vient de l'éditeur du jeu. Le nom « Riff Racer » peut apparaître en texte, pas sous forme de logo imité.
- **Mode clair et mode sombre** : les deux, selon la préférence du système.
- **Mobile** : le site doit être utilisable sur téléphone (on peut lire les explications sur son téléphone et faire la manipulation sur son PC), mais l'action principale se fait sur PC.

Je veux un design qui crée un petit **système** (couleurs, typographie, composants) réutilisable pour les pages futures listées plus bas.

---

## Interface 1 : la page « Connecter mon jeu » (prioritaire, existe déjà)

C'est la page d'accueil du serveur (`http://adresse-du-serveur/`). Elle a **un seul objectif** : que le joueur reparte avec un fichier `ParseOctane.dll` modifié, et sache quoi en faire.

### Ce qu'elle doit raconter

1. **Pourquoi** : les serveurs officiels sont fermés, et sans serveur le jeu ne crée plus de circuits. Ce serveur prend le relais.
2. **Comment** : le jeu contient un fichier, `ParseOctane.dll`, qui indique à quel serveur se connecter. On modifie ce fichier pour qu'il pointe vers ce serveur.
3. **Rassurer** :
   - le fichier est modifié **directement dans le navigateur**, il n'est jamais envoyé sur Internet ;
   - seule l'adresse du serveur change dans le fichier, rien d'autre ;
   - on peut revenir en arrière en remettant l'ancien fichier, donc il faut en garder une copie.
4. **L'état du serveur** : un indicateur « serveur en ligne » (la page est servie par le serveur, donc s'il s'affiche, le serveur marche).

### Le parcours, en 4 étapes

1. **Trouver le fichier** : dans Steam, clic droit sur Riff Racer → *Gérer* → *Parcourir les fichiers locaux*. Le fichier s'appelle `ParseOctane.dll`. Conseil : en faire une copie avant de le remplacer.
2. **Déposer le fichier** sur la page (glisser-déposer ou clic pour parcourir).
3. **Vérifier l'adresse du serveur** : un champ prérempli avec la bonne adresse. La plupart des gens n'y toucheront pas. C'est une option avancée, qui peut être repliée ou discrète.
4. **Télécharger** le fichier modifié, puis le mettre à la place de l'ancien dans le dossier du jeu et lancer le jeu.

### Les états à designer

| Élément | États |
|---|---|
| Zone de dépôt | vide ; survol pendant un glisser-déposer ; fichier reconnu (nom du fichier + « pointe actuellement vers *adresse* ») ; fichier refusé (ce n'est pas le bon fichier) |
| Champ adresse | valide, avec compteur « 23 / 31 caractères » ; invalide (« sans / final », « uniquement http://hote ou http://hote:port ») ; trop long (plus de 31 caractères) |
| Bouton télécharger | désactivé (pas de fichier ou adresse invalide) ; actif ; succès (« C'est prêt : le jeu se connectera à *adresse* ») |
| Message d'erreur | fichier non reconnu ; structure du fichier inattendue |

Cas particulier à rendre lisible : si le fichier déposé **pointe déjà vers ce serveur**, le dire (« Ton jeu est déjà connecté à ce serveur, rien à faire »).

### Questions fréquentes (repliables)

- **Le jeu est revenu à l'ancien serveur ?** Une vérification des fichiers ou une mise à jour Steam remet le fichier d'origine. Il suffit de refaire la manipulation.
- **Comment revenir en arrière ?** Remettre la copie de l'ancien fichier.
- **C'est sans danger ?** Seule l'adresse du serveur est modifiée, et le fichier ne quitte pas l'ordinateur.
- **L'option pour créer un circuit est grisée dans le jeu ?** Vérifier que le fichier modifié est bien à sa place et que le jeu a été relancé.

### Pied de page

- « Projet communautaire non officiel, sans lien avec l'éditeur de Riff Racer. »
- « Aucun fichier du jeu n'est distribué par ce site. »
- Crédits : basé sur riffapi-local de rebane2001 ; lien vers le dépôt GitHub du projet.

### Contraintes techniques (à respecter pour que je puisse intégrer le design)

- **Un seul fichier HTML** autonome, avec CSS et JavaScript intégrés. Pas de framework, pas de build.
- **Aucune ressource externe** : pas de CDN, pas de police Google, pas de traqueur. Le serveur peut être hébergé n'importe où et doit fonctionner seul. Utiliser des polices système, ou une police embarquée en SVG ou en base64 si vraiment nécessaire.
- La logique existe déjà dans un module JavaScript à importer tel quel :
  ```js
  import { patchDll, readDllUrl, validateUrl, MAX_URL_LENGTH } from "./patch-dll.js";
  // validateUrl(url: string)                    → message d'erreur (string) ou null si valide
  // readDllUrl(dll: Uint8Array)                 → adresse actuelle du fichier ; lève une erreur si fichier non reconnu
  // patchDll(dll: Uint8Array, url: string)      → nouveau fichier (Uint8Array) ; lève une erreur en cas de problème
  // MAX_URL_LENGTH                              → 31
  ```
- L'adresse par défaut est injectée par le serveur à cet endroit exact du script, qu'il faut garder tel quel :
  ```js
  const configuredUrl = /*PUBLIC_URL*/"";
  // si vide : utiliser `http://${location.host}`
  ```
- Le fichier téléchargé doit s'appeler exactement `ParseOctane.dll`.
- Accessibilité : contrastes suffisants, navigation au clavier (la zone de dépôt doit être activable au clavier), messages d'état annoncés aux lecteurs d'écran.
- Pas de défilement horizontal sur mobile (largeur 375 px minimum).

---

## Interface 2 : l'actu affichée dans le menu du jeu

Le jeu a un encart « actualités » dans son menu principal. Le serveur choisit son **titre** et son **texte**. C'est le seul endroit du jeu dont on contrôle le contenu.

Contraintes :
- **texte brut uniquement** : pas de mise en forme, pas d'image, pas de lien cliquable ;
- **éviter les accents et caractères spéciaux** (la police du jeu ne les affiche peut-être pas) ;
- retour à la ligne possible ;
- **court** : un titre de quelques mots, et 2 ou 3 lignes de texte.

Ce que j'attends : **des propositions de textes** (titre + message) pour :
- le message par défaut : « tu es connecté au serveur communautaire » ;
- une annonce de nouveauté (exemple : le mod Jellyfin est disponible) ;
- un message de maintenance.

---

## Interface 3 : le mod Jellyfin dans le jeu (futur)

Le mod ajoutera un lecteur **« Jellyfin »** dans l'explorateur de fichiers intégré au jeu, à côté de `C:` et `D:`. On ne peut pas créer d'interface : le jeu affiche simplement des **noms de dossiers et de fichiers** dans sa propre liste. Le seul levier de design, ce sont donc ces noms.

Ce que j'attends : **une convention de nommage** claire et agréable à parcourir dans une simple liste :
- le nom du lecteur ;
- les dossiers de premier niveau (par exemple : Artistes, Albums, Playlists, Ajouts récents...) ;
- le format des noms de morceaux (par exemple « Artiste - Titre » ; faut-il le numéro de piste ou la durée ?) ;
- comment signaler, par un simple nom de dossier ou de fichier, un état comme « serveur Jellyfin injoignable » ou « configuration manquante ».

Il faut aussi une **page web « Mod Jellyfin »** sur le site : à quoi sert le mod, comment le télécharger et l'installer (déposer un fichier dans le dossier du jeu et remplir un fichier de configuration avec l'adresse du serveur Jellyfin et une clé d'API), et comment le désinstaller (supprimer le fichier).

---

## Interfaces 4 : pages futures (à esquisser pour que le système de design tienne)

Pas besoin de maquettes détaillées, mais le système de design doit pouvoir les accueillir :

- **Classements** : meilleurs temps par circuit, un circuit correspondant à une musique (titre + artiste). Pochette d'album si disponible.
- **Circuits** : la liste des circuits créés par les joueurs, avec recherche par musique ou artiste.
- **Profil joueur** : pseudo, voiture favorite, genre musical favori, niveau, circuits créés, meilleurs scores.
- **Page d'administration** (pour la personne qui héberge le serveur) : état du serveur, nombre de joueurs connectés, journal des requêtes du jeu que le serveur ne sait pas encore traiter. Plus technique, réservée à l'hébergeur.
- **Navigation commune** entre ces pages, avec « Connecter mon jeu » toujours accessible en premier.

---

## Ce que j'attends en sortie

1. La page « Connecter mon jeu » complète, **avec tous ses états**, en clair et en sombre, sur ordinateur et mobile, dans un fichier HTML qui respecte les contraintes techniques ci-dessus.
2. Les textes de l'actu du jeu (interface 2).
3. La convention de nommage du mod Jellyfin et la page « Mod Jellyfin » (interface 3).
4. Une esquisse du système de design (couleurs, typographie, composants) qui montre comment il s'appliquerait aux pages futures (interfaces 4).
