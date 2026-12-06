# Gaps relative to Editroom for Mac

These are intentional limits of this Windows port, not unfinished claims of parity.

- Free-form Local Magic needs Apple Intelligence on Mac. Here `LocalBrain` is unavailable. Recognized commands still edit the project. See `src/magic/LocalMagic.cpp`.
- Speech transcription is not Apple's SpeechAnalyzer. A transcript can be supplied to the caption layout; a local Whisper model is not bundled.
- Vision classification labels and aesthetic scores are not available. Focus is a Laplacian variance. Music tempo uses the same onset-and-autocorrelation idea as `MediaAnalyzer.beats`.
- Voice isolation (`AUSoundIsolation`) is hidden. An offline model was not accepted against the 6 dB criterion because no evaluation recording was available.
- Export upscale is a spatial scale inside the frame fit, not MetalFX.
- HDR and Apple Log conversion math is in `SourceColor::toRec709`. Display of a true HDR swap chain and a Mac pixel comparison are not verified (`reference/README.md`).
- Photos file promises and macOS security-scoped bookmarks are ignored. Media is resolved by path, then by `relativePath`.
- Sparkle and the macOS DMG appcast are not used.
- A round-trip against a `.room` written by the Mac app was not executed in this environment. The reader follows the Swift defaults for a missing project object.

## Interface Qt (mise à jour)

Fenêtre unique (1480×940, minimum 1080×680) avec onglets de projet, bibliothèque, visionneuse, inspecteur fixe de 320 px, timeline, menus Editroom/File/Edit/Clip/Mark/View, fenêtre d’export (aperçu du recadrage), file d’export avec pastille, réglages à quatre onglets, Magic local, menus contextuels de clips, de vides, de pistes, de règle et de sous-titres. Limites connues :

- Les sous-titres ne sont pas générés (pas de modèle de reconnaissance vocale). La piste C1 et le style de sous-titres existent, les entrées « Add Captions » et « Generate Captions » sont désactivées.
- Les onglets Claude et ChatGPT de Magic passent par le serveur MCP (`Editroom.exe --mcp`), pas par une connexion directe. Seul l’onglet Local agit dans l’application.
- Le serveur MCP n’expose que `add_title`, `get_project` et l’historique.
- Le PCM mis en mémoire pour le son est limité à 30 minutes par média.
- L’ombre portée d’un clip (`dropShadow`) est enregistrée dans le fichier mais pas dessinée.
- La pastille d’export, la pile d’annulation de Magic et l’autosave n’ont été vérifiées que par l’export en ligne de commande (`--export`) et des captures (`--screenshot`, `--dialog`), pas par une session de montage complète à la souris.
