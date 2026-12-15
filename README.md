# StreetContacts

Plugin VISE (Windows x64) qui ajoute l'application **StreetContacts** dans le téléphone du jeu.

- L'application s'affiche directement sur l'écran du téléphone, en perspective.
- Prends en photo une passante en portrait proche (2,5 m maximum, cadrée au moins 1 s), puis appuie sur **F2** pour créer un nouveau contact.
- Clavier : flèches haut/bas, Entrée, Retour arrière. Manette Xbox prise en charge.
- Les contacts sont enregistrés dans `plugins\StreetContacts\contacts.json`, jamais dans les sauvegardes du jeu.
- Le plugin ne fait que lire le jeu : il n'y écrit jamais.

## Organisation du dépôt

```
src/                 code du plugin (plugin.cpp + en-têtes)
  probe/             lecture de la cible visée par la caméra
tests/               tests hors jeu (app, pad, render, store, watch)
data/StreetContacts/ fichiers à copier à côté du plugin (icône, sons, images ui)
scripts/build.bat    compilation rapide sans CMake
scripts/make_ui.ps1  régénère les images ui (powershell -File scripts\make_ui.ps1 -out data\StreetContacts\ui)
CMakeLists.txt       compilation avec CMake
```

## Compiler

Il faut Visual Studio Build Tools (C++ x64) et le SDK VISE (le dossier `include` qui contient `vise.h`).

**Méthode rapide :**

```bat
scripts\build.bat
```

Le script prend le SDK dans `sdk\VISE-Offline-Luau-0.1.0-windows-x64\include` (dossier local, pas publié sur GitHub). Ailleurs, indique-le avant : `set VISE_SDK=C:\chemin\vers\include`.

Le script compile `build\Glass.asi`, puis compile et lance tous les tests.

**Avec CMake :**

```bat
cmake -B build -A x64 -DVISE_SDK=C:\chemin\vers\VISE\include
cmake --build build --config Release
ctest --test-dir build -C Release
```

Avec CMake, le plugin s'appelle `StreetContacts.asi` au lieu de `Glass.asi`. Le nom du fichier ne change rien au fonctionnement.

## Installer

Dans le dossier `plugins` du jeu :

```
plugins\
  Glass.asi                 (le plugin compilé)
  StreetContacts\
    icon.png
    glass\open.wav, reply.wav, select.wav, tick.wav
    ui\                     (images de l'application)
```

Copie le contenu de `data\StreetContacts\` dans `plugins\StreetContacts\`.

Les fichiers compilés (`.asi`, `.exe`…) ne sont pas mis dans le dépôt. Pour partager une version prête à l'emploi, utilise les **Releases** de GitHub.
