# Editroom pour Windows

![Editroom pour Windows sur le thème sombre : bibliothèque, aperçu, inspecteur et table de montage](docs/screenshot-windows.png)

> **Version Windows d’Editroom.** Editroom est un monteur vidéo créé pour **macOS** par Robbie ([robbietilton](https://github.com/robbietilton)) : [robbietilton/Editroom](https://github.com/robbietilton/Editroom). Ce dépôt en est le portage Windows, réécrit en C++20 avec Qt, FFmpeg, Direct3D 11 et WASAPI. Ce n’est pas un fork Git : le code Swift n’a pas été repris, mais la version macOS reste la référence du montage et du format de projet `.room`. Tout le mérite du concept et du design revient à Robbie.

## Lancer

Si l’application est déjà compilée :

```powershell
.\build\release\Release\Editroom.exe
```

Pour la compiler : Visual Studio 2022 (C++ x64), CMake 3.31 ou plus récent, et le SDK Windows 10.0.26100. Depuis la racine du dépôt :

```powershell
./scripts/bootstrap.ps1
cmake --preset windows-x64-release
cmake --build --preset windows-x64-release --parallel 4
ctest --preset windows-x64-release --output-on-failure
```

`bootstrap.ps1` télécharge Qt 6.8.3 et un FFmpeg LGPL. `Editroom --smoke` ouvre la fenêtre puis la ferme. `Editroom --mcp` parle MCP sur l’entrée standard. `scripts\package.ps1` produit un ZIP.

## Comment le portage a été fait

Le Swift macOS n’a pas été traduit ligne à ligne. AVFoundation, Core Image et Metal n’existent pas sous Windows. Le montage (clips, pistes, annulation, fichier `.room`) a été réécrit en C++20. L’interface est en Qt. FFmpeg décode et, pour l’export, passe par les encodeurs Media Foundation (`h264_mf`, `hevc_mf`, `aac_mf`), sans libx264. La lecture dessine les images avec Direct3D 11, sans les recopier vers le processeur quand le décodage matériel est actif.

Compositor pour Windows a servi de modèle pour la chaîne de compilation (CMake, Qt, Direct3D). Son code n’est pas lié : c’est un éditeur photo, pas un monteur.

Les fonctions propres à Apple (Intelligence, Vision, isolation vocale, Sparkle) ne sont pas reproduites. Le détail est dans `docs/gaps.md`. Le compte-rendu du portage pour un agent est dans `docs/memoire-portage.md`.

## Les douze étapes

1. **Outils.** Dépôt, Qt, FFmpeg LGPL, fenêtre vide.
2. **Montage.** Modèle `.room`, couper, déplacer, rogner, annuler, et les formules de couleur et de vitesse.
3. **Une image.** Décodage FFmpeg et compositeur logiciel, pour les tests.
4. **Lecture.** Lecture Direct3D, timeline, enregistrement, export H.264 simple.
5. **Image.** Étalonnage, effets, transitions, vitesse, recadrage, FCPXML.
6. **Son.** Formes d’onde, ducking, loudness, limiteur.
7. **Interface.** Thèmes, inspecteur, timeline, bibliothèque.
8. **Sous-titres.** Découpage des phrases. La transcription Apple n’est pas reprise.
9. **Analyse.** Tempo musical et netteté. Pas les mots-clés Vision.
10. **Magic local.** Commandes reconnues, sans le modèle Apple Intelligence.
11. **MCP.** Serveur local pour les agents, et le mode `--mcp`.
12. **Reste.** Conversion Log et HDR, note sur l’upscale, mises à jour, ZIP.

## Licence

MIT, copyright Wonder Assembly LLC (voir `LICENSE`), comme le dépôt macOS d’origine. Qt et FFmpeg gardent leurs licences.
