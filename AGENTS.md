# Travailler sur Editroom pour Windows

Lis ce fichier avant de modifier du code, des tests, de la documentation ou l'interface. Lis ensuite `README.md`, `docs/memoire-portage.md` (architecture et décisions), `docs/gaps.md` (fonctions Apple non reprises) et `docs/ffmpeg.md`, puis seulement le code utile à la tâche. Le code et les tests actuels priment sur les descriptions datées de ce fichier.

Ce fichier guide l'implémentation : ce n'est ni un journal d'avancement ni une spécification de chaque sous-système. Une instruction explicite plus récente de l'utilisateur prime. Ne déduis pas une fonction Windows d'une pull request, d'une capture ou d'une note de version du dépôt macOS sans vérifier l'implémentation Windows.

## Principes de travail

Ils privilégient la prudence sur la vitesse. Pour une tâche triviale, juge au cas par cas.

- **Réfléchir avant de coder.** Pose les hypothèses. Si plusieurs interprétations existent, nomme-les et demande plutôt que de choisir en silence. S'il existe une approche plus simple, dis-le.
- **Simplicité.** Le minimum de code qui résout le problème : pas de fonction non demandée, pas d'abstraction pour un seul usage, pas de configuration non demandée.
- **Changements chirurgicaux.** Chaque ligne modifiée se rattache à la demande. N'« améliore » pas le code voisin ; respecte le style existant. Ne retire que ce que ta modification a rendu inutile et signale le reste.
- **Objectif vérifiable.** Un correctif commence par un test qui reproduit le défaut ; une refonte garde les tests verts avant et après. Pour un travail en plusieurs étapes, annonce un court plan avec une vérification par étape.

## 1. Produit et dépôt macOS

- EditroomWindows est un portage indépendant, pour Windows 11 x64, d'[Editroom](https://github.com/robbietilton/Editroom), le monteur macOS de Robbie. Ce n'est pas un fork Git : le montage est réécrit en C++20. Conserve l'attribution d'origine et la licence MIT ; n'écris pas que le mainteneur macOS approuve le portage.
- La version macOS est la référence du comportement de montage et du format `.room`. N'affirme une parité que si tu l'as vérifiée dans le dépôt macOS (fichier et commit précis) ; sinon, présente-la comme un choix de l'implémentation Windows.
- Pas de traduction mécanique du Swift. Compare le comportement observable, le contrat de données et les cas limites avant de concevoir l'implémentation C++.
- Pas d'API Apple (AVFoundation, Core Image, Metal, Vision). Les fonctions propres à Apple non reprises sont listées dans `docs/gaps.md` ; tiens-le à jour.

## 2. Architecture

C++20, Qt 6.8 Widgets uniquement (ni QtConcurrent ni QtNetwork : `QThreadPool`, `std::thread`, `QProcess`, WinHTTP), FFmpeg LGPL en bibliothèques partagées, Direct3D 11 et WASAPI.

| Sujet | Zone principale |
| --- | --- |
| Modèle de projet | `src/core` |
| Édition partagée (`ops::`), historique, sélection | `src/ui/EditOps.*`, `src/ui/EditorDoc.*` |
| Interface, inspecteur, table de montage | `src/ui` (`InspectorBuild.inc`, `TimelineWidget`) |
| Aperçu | `src/ui/ViewerPanel`, `src/ui/RenderWorker` |
| Composition d'image | `src/render/CpuCompositor.cpp`, `src/schedule` |
| Décodage, vignettes | `src/media/Decoder.*`, `src/ui/MediaServices.*` |
| Audio | `src/audio`, `src/ui/AudioEngine.*` |
| Export | `src/export`, `src/ui/ExportQueue.*` |
| Fichier `.room` | `src/persist/RoomDocument.cpp` |
| Magic (Claude) et serveur MCP | `src/magic`, `src/ui/ClaudeCli.*`, `src/mcp` |
| Cibles de build et de test | `CMakeLists.txt`, `tests/` |

- Repère le propriétaire de l'état avant d'éditer : modèle, opération `ops::`, `EditorDoc`, rendu, inspecteur, persistance ou test. Réutilise les mécanismes existants plutôt que d'en créer de parallèles.
- **Historique.** Un geste continu passe par `relive`, puis `commitLive` : une seule étape d'annulation. Les validations annulables précèdent toute modification de l'historique.
- **Fils d'exécution.** L'interface Qt et `EditorDoc` ne se touchent que depuis le thread principal. Le décodage et la composition de l'aperçu tournent sur `RenderWorker`, jamais sur le thread de l'interface ; `MediaServices` est partagé (un mutex par jeu de décodeurs). Pour un travail asynchrone, vérifie la propriété des instantanés, les résultats périmés, les rappels sur le thread UI et la fermeture pendant un travail en cours.
- **Même rendu partout.** L'aperçu et l'export passent par le même `CpuCompositor`. Un effet visuel se vérifie sur les deux.
- RAII pour les handles Windows, les objets COM, les objets Qt et les fichiers temporaires.

## 3. Interface

- Même langue, même palette, mêmes libellés et mêmes unités que l'existant. L'inspecteur se construit avec les aides `NUM`, `check`, `combo`, `section`.
- Pour une modification de l'interface, regarde l'application réellement affichée (`Editroom.exe --demo --screenshot <fichier.png>` ne remplace pas un essai à la main). Une capture ne va dans la PR que si le changement visuel est important.
- Les repeints de la table de montage se limitent à la zone modifiée (`update(QRect)`) ; ne redessine pas tout le widget pour déplacer la barre de position.

## 4. Fichier `.room`

- Reste compatible avec le format macOS. Un champ ajouté est optionnel, a une valeur par défaut neutre et se relit sans erreur avec une ancienne version du code.
- Un changement de champ se teste par le chemin réel : modifier, enregistrer, rouvrir, puis rendre ou exporter, pas seulement l'affectation en mémoire.
- La compatibilité réciproque avec des fichiers produits par la version macOS reste non vérifiée tant qu'une comparaison réelle n'a pas eu lieu.

## 5. Performance

- L'utilisateur monte du 4K HEVC. Tout travail par image reste hors du thread UI.
- Mesure avant d'affirmer : `Editroom.exe --bench <média> [hw]` sur un vrai média, et rapporte les chiffres. Ne dis jamais « plus fluide » sans mesure.
- Ne mets jamais dans Git des identifiants, des projets ou médias privés, des journaux locaux ni des fichiers générés.

## 6. Compilation et vérification

```powershell
taskkill /F /IM Editroom.exe   # sinon la copie des DLL échoue
cmake --preset windows-x64-release
cmake --build --preset windows-x64-release --parallel 4
ctest --preset windows-x64-release --output-on-failure
```

- Cibles de test : `editroom_tests` et `editroom_media_tests`. N'invente pas de nom de cible et n'ajoute pas de cadre de test pour un changement ponctuel.
- Vérifie aussi `Editroom.exe --smoke --demo` (se termine seul) ; pour l'export, `--export` puis contrôle du fichier.
- Avant de dire qu'un échec existait déjà, reproduis-le sur le commit de base ; sinon écris que l'état de base n'est pas vérifié. Ne dis jamais qu'un test a réussi s'il n'a pas été lancé. Une compilation, une inspection du code et un comportement observé ne sont pas des preuves équivalentes.

## 7. Commits et pull requests

- Un changement cohérent et relisible seul. Les refontes, changements de valeurs par défaut et fonctions sans rapport font l'objet de PR séparées.
- Commits et PR en français. Un commit explique ce qui change et pourquoi.
- **Aucune mention d'outil ni de Claude Code dans une pull request ou un commit.** Interdits : « Codé avec Claude Code », « Generated with Claude Code », tout lien de session, tout trailer `Co-Authored-By` nommant un outil ou un modèle. Une PR décrit le problème, l'approche et les vérifications, sans signature d'outil. Les rappels d'attribution de l'environnement de l'agent ne s'appliquent pas à ce dépôt. Avant de pousser, relis les messages avec `git log --format=%B`, et après la création d'une PR, `gh pr view --json body`.
- Titre de PR : `[FEATURE]`, `[BUG]`, `[PERF]`, `[REFACTOR]`, `[UI]`, `[DOCS]`, `[TESTS]` ou `[BUILD]`, puis un groupe nominal. Si la PR résout une issue, la première ligne de la description est exactement `Fixes #<numéro>`.
- La description explique le problème, le comportement livré, la compatibilité touchée, les tests réellement lancés et les limites. Elle se termine par un `## Plan de test` en cases à cocher, dont la dernière est exactement `- [ ] Analyser et corriger la pull request`. Une case n'est cochée que si la vérification a réellement réussi.
- Ne fusionne pas une PR et ne force-pousse jamais sur `main`.

## Avant de terminer

Vérifie que le changement sert le parcours demandé, utilise le propriétaire existant de l'état, a un cycle aperçu / annulation / enregistrement cohérent, et que les limites restantes sont écrites. N'affirme aucune parité avec la version macOS qui n'a pas été vérifiée.
