# Mémoire du portage Editroom Windows

Fichier de contexte pour un agent. Le code de `EditroomWindows` prime sur ce document. Le dépôt macOS `Editroom` est la référence du comportement et du format `.room`. Ne pas le modifier pour le portage. Ne pas lier les bibliothèques de `CompositorWindows` : c’est un éditeur photo, pas un monteur.

## Décisions

- Langage C++20, interface Qt Widgets 6.8.3, pas de Rust, pas de Swift sous Windows.
- Nouveau dépôt frère, pas un dossier dans le projet Xcode.
- Le `Project` JSON `.room` (`SavedDocument.version = 1`) reste le format. Les bookmarks macOS sont ignorés. Résolution : `path`, puis `relativePath` à côté du projet.
- FFmpeg LGPL partagé décode. L’export H.264, HEVC et AAC utilise `h264_mf`, `hevc_mf`, `aac_mf`. Ne pas lier libx264, libx265 ni fdk-aac.
- Deux chemins image : `CpuCompositor` pour les tests, le repli et l’export ; `GpuCompositor` (Direct3D 11, `shaders/Composite.hlsl`) pour un dessin sans readback. L’aperçu visible n’utilise pas une swap chain enfant.
- Undo par copies de `Project` (`src/core/History.h`), comme `EditorModel` sur Mac.
- Caches prévus sous `%LOCALAPPDATA%\Editroom\` (`src/app/Services.cpp`, `cacheDir`).

## Pourquoi pas une traduction Swift

Sur Mac, le temps réel vient d’AVFoundation et de Core Image sur Metal (`Editroom/Engine/TimelineCompositor.swift` demande des frames YUV compatibles Metal). Ces API n’existent pas sous Windows. Le modèle, les formules de grade, `SpeedRamp`, les fondus et le loudness ont été réécrits en C++ à partir du Swift. Le reste a été réimplémenté.

CompositorWindows a seulement fourni le modèle de build : CMake, presets Visual Studio 2022, Qt vendored, Direct3D. Son `Document`, son format `.comp` et ses filtres photo ne sont pas réutilisés.

## Où est le code

| Rôle | Fichiers |
| --- | --- |
| Types, projet, montage, undo | `src/core/Types.*`, `Project.*`, `History.h` |
| JSON `.room` | `src/persist/RoomDocument.*` |
| Couleur, LUT, hue, levels, Log/HDR vers Rec.709 | `src/core/ColorMath.*` |
| Calques visibles à un temps | `src/schedule/TimelineSchedule.*` |
| Compositeur CPU | `src/render/CpuCompositor.*` |
| Son, waveform, ducking, LUFS, limiteur | `src/audio/AudioMath.*`, `WasapiOutput.*` |
| Décodage et encodage FFmpeg | `src/media/Decoder.*`, `Encoder.*` |
| Export MP4, WAV, FCPXML | `src/export/ExportJob.*` |
| Direct3D | `src/present/GpuCompositor.*`, `shaders/Composite.hlsl` |
| Horloge de lecture | `src/play/Playback.*` |
| Fenêtre | `src/ui/MainWindow.*`, `PreviewWidget.*`, `TimelineWidget.*` |
| Sous-titres | `src/core/Captions.*` |
| Tempo et netteté | `src/analysis/Analysis.*` |
| Magic local | `src/magic/LocalMagic.*` |
| MCP | `src/mcp/McpServer.*`, `Editroom --mcp` |
| Réglages, caches, message de mise à jour | `src/app/Services.*` |
| Tests | `tests/test_main.cpp`, `tests/test_media.cpp` |

JSON : `third_party/nlohmann/json.hpp` 3.11.3. Qt et FFmpeg sont dans `dependencies/`, ignorés par git, décrits dans `dependencies.lock.json`.

## Les douze étapes, et ce qui est vraiment en place

1. **Outils.** `scripts/bootstrap.ps1`, `CMakePresets.json` (`windows-x64-release` et `windows-x64-debug`), fenêtre Qt 1480×940, minimum 1080×680.
2. **Montage.** Lecture et écriture `.room`, défauts Swift si les clés manquent, rejet si `version` ou `project` objet sont absents. Split, écrasement sur la même piste, clips liés, undo. `SpeedRamp` reprend Simpson à 24 pas et 40 itérations. Looks et cube 32³ dans `GradeBaker`.
3. **Une image.** `Decoder::frameAt` produit un RGBA. `CpuCompositor` dessine solides, pile de pistes et fit contain. Tests `compose_solid`, `compose_stack`, `compose_fit`.
4. **Lecture et export simple.** `Playback` avance le temps. L’export solide rouge H.264 est testé (`export_solid`). L’UI enregistre, ouvre, importe par glisser-déposer et exporte un MP4.
5. **Image avancée.** Grades, hue, levels et chroma key sont dans le compositeur CPU et le shader. Transitions dissolve et wipe, vitesse, freeze et reverse sont dans le modèle et le schedule. `exportFcpxml` écrit un FCPXML 1.10 minimal, pas une traduction complète de `FCPXMLExporter.swift`.
6. **Son.** Waveforms, ducking, `PeakLimiter` et `measureLoudness` (filtres K de `Loudness.swift`). WASAPI existe mais n’est pas branché sur le bouton Play de la fenêtre.
7. **Interface.** Bibliothèque, aperçu, thème, champ Look, timeline à quatre pistes, bouton Play. Ce n’est pas l’inspecteur Mac. Les thèmes Grey, Amber, Light et Auto sont listés mais ne changent pas encore la palette.
8. **Sous-titres.** `layoutCaptions` reprend `maxChars` 26, `maxSeconds` 2.6 et une pause de 0,5 s. Aucun modèle Whisper n’est livré.
9. **Analyse.** `detectTempo` suit l’idée de `MediaAnalyzer.beats` (flux spectral, autocorrélation). `measureImage` est une variance de Laplacien. Pas de labels Vision ni de score esthétique.
10. **Magic.** Sans Apple Intelligence. Une demande de titre entre guillemets ajoute un clip texte. « black and white » ou « mono » pose le look Mono. Le reste ne modifie pas le projet et renvoie `localBrainUnavailable()`.
11. **MCP.** Écoute `127.0.0.1:47920`, ou un port libre si 47920 est pris. `tools/list` annonce des outils. Seuls `add_title`, `get_project` et `history` sont réellement traités. Les autres répondent qu’ils ne sont pas disponibles.
12. **Distribution.** `scripts/package.ps1` zippe `build/release/Release`. `checkUpdate` dit qu’aucun flux Windows n’est configuré. L’appcast Sparkle Mac n’est pas utilisé. La conversion Log, HLG et PQ vers Rec.709 est dans `SourceColor::toRec709`. Il n’y a pas d’affichage HDR ni de comparaison d’images Mac (`reference/README.md`, statut `blocked_reference`).

Les écarts assumés sont aussi dans `docs/gaps.md` et `docs/ffmpeg.md`.

## Dépendances épinglées

- Qt 6.8.3 qtbase MSVC 2022 x64. SHA-256 `41688269FAC0565DB956C66D9EECAE777D16197E0C02CD81B88640C1F5D73D3F`. L’archive s’extrait dans `dependencies/qt`, pas à la racine d’un autre dépôt.
- FFmpeg `N-129473-g979c397ce7-20261203`, zip BtbN `ffmpeg-master-latest-win64-lgpl-shared`. SHA-256 `31F83B314552E01ABF7A4BD91F1452F3670079EEC72AF3DB76457B700F689461`. L’URL `latest` peut changer : si le hash ne correspond plus, ne pas accepter le nouveau zip sans mettre à jour le lock. Config utile : `--disable-libx264 --disable-libx265 --disable-libfdk-aac`, hwaccel `d3d11va`.
- nlohmann/json 3.11.3, SHA-256 `9BEA4C8066EF4A1C206B2BE5A36302F8926F7FDC6087AF5D20B417D0CF103EA6`.

Une extraction de Qt a un moment atterri dans le dépôt macOS (`bin`, `lib`, `include`, etc.). Ces dossiers non suivis ont été supprimés. Vérifier `git status` dans `Editroom` avant de croire qu’il est sale à cause du portage.

## Compiler et lancer

Les commandes échouent dans `Editroom`. Il faut être dans `EditroomWindows`.

```powershell
./scripts/bootstrap.ps1
cmake --preset windows-x64-release
cmake --build --preset windows-x64-release --parallel 4
ctest --preset windows-x64-release --output-on-failure
.\build\release\Release\Editroom.exe
```

Générateur : Visual Studio 17 2022 x64, SDK `10.0.26100.0`. L’exécutable est une application WIN32. Fermer `Editroom.exe` avant de relinker, sinon `LNK1104`. `windeployqt` copie Qt à côté de l’exe. `Editroom --smoke` quitte après 200 ms.

Les 25 tests CTest sont passés après la dernière correction de loudness. Un sinus stéréo à −20 dBFS, 1 kHz, 48 kHz, mesure −20 LUFS à 0,3 près. Ne pas remplacer cet attendu par −23 : ce chiffre est le niveau RMS d’un seul canal, pas le LUFS stéréo de ce signal.

## Corrections d’interface déjà faites

- Une swap chain `DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL` sur le widget d’aperçu affichait un rectangle blanc et une seconde copie des menus. `PreviewWidget` est redevenu un `QWidget` Qt : fond noir, texte « Drop a video here », image RGBA si un clip est sous la tête de lecture. `GpuCompositor` reste utilisé par `play_no_readback`, pas par cette fenêtre.
- Le bouton Play était un `QPushButton` seul dans un `QVBoxLayout`, donc étiré sur toute la largeur. Il fait 88×32 et il est centré dans une barre horizontale.
- Le timer ne reconstruit plus toute la bibliothèque à chaque tick. Il n’avance la lecture que si Play est actif.

## Ce qu’il ne faut pas conclure

- La fenêtre n’a pas la parité visuelle d’Editroom Mac. Pas de barre d’outils complète, pas d’inspecteur de grade, pas de formes d’onde dessinées, pas de son sur le bouton Play.
- `textureAt` peut encore faire un readback si le frame matériel n’est pas en `AV_PIX_FMT_D3D11`. Le chemin de test `play_no_readback` vérifie `GpuCompositor::cpuReadbacks`, pas le widget Qt.
- Le round-trip avec un `.room` écrit par l’application Mac n’a pas été exécuté.
- Les formules de `ColorMath.cpp` et `AudioMath.cpp` sont un port des fichiers Swift cités. Les vérifier dans ces fichiers avant de les changer.
