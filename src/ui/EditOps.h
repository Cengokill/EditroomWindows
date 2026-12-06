#pragma once

#include "ui/EditorDoc.h"

#include <QString>
#include <QStringList>

namespace editroom {

// Editing commands shared by the menus, the context menus, the toolbar and the keyboard.
namespace ops {

struct Clipboard {
    std::vector<Clip> clips;
    std::optional<Clip> properties;
    std::optional<Clip> grade;
};
Clipboard& clipboard();

bool hasSelection(const EditorDoc& doc);
bool selectionHasVisual(const EditorDoc& doc);
bool selectionHasAudio(const EditorDoc& doc);

// Library
QStringList importFiles(EditorDoc& doc, const QStringList& paths, QString* problem = nullptr);
void removeAssets(EditorDoc& doc, const std::vector<Uuid>& ids);
void relocateAsset(EditorDoc& doc, const Uuid& id, const QString& newPath);
void reloadAsset(EditorDoc& doc, const Uuid& id);
void matchSequenceToAsset(EditorDoc& doc, const MediaAsset& asset);
// Puts library items on the timeline at `at`. Returns the clips created.
std::vector<Uuid> addAssets(EditorDoc& doc, const std::vector<Uuid>& assets, double at, const std::optional<Uuid>& track = std::nullopt);
// Same placement as addAssets, but on a Project the caller owns (used by Magic).
std::vector<Uuid> placeAssetIn(Project& p, const Uuid& asset, double at, const std::optional<Uuid>& track = std::nullopt);
void addText(EditorDoc& doc, double at, const std::optional<Uuid>& track = std::nullopt);
void addSolid(EditorDoc& doc, double at, const std::optional<Uuid>& track = std::nullopt);

// Clips
void splitAtPlayhead(EditorDoc& doc);
void splitClipAt(EditorDoc& doc, const Uuid& clip, double t);
void deleteSelection(EditorDoc& doc, bool ripple);
void duplicateSelection(EditorDoc& doc);
void detachAudio(EditorDoc& doc);
void freezeFrame(EditorDoc& doc);
void reverseSelection(EditorDoc& doc);
void setSpeed(EditorDoc& doc, double speed);
void setTransition(EditorDoc& doc, std::optional<TransitionKind> kind, bool out);
void evenOutLevels(EditorDoc& doc);
void removeFades(EditorDoc& doc);
void copyClips(EditorDoc& doc);
void cutClips(EditorDoc& doc);
void pasteClips(EditorDoc& doc);
void copyProperties(EditorDoc& doc);
void pasteProperties(EditorDoc& doc);
void copyGrade(EditorDoc& doc);
void pasteGrade(EditorDoc& doc);
void rippleTrimStart(EditorDoc& doc);
void rippleTrimEnd(EditorDoc& doc);
void closeAllGaps(EditorDoc& doc);
void deleteGap(EditorDoc& doc, const Uuid& track, double t);
void matchSequenceToClip(EditorDoc& doc);

// Marks
void addMarker(EditorDoc& doc);
void markIn(EditorDoc& doc);
void markOut(EditorDoc& doc);
void clearInOut(EditorDoc& doc);

// Navigation
double previousEdit(const Project& p, double t);
double nextEdit(const Project& p, double t);

}  // namespace ops
}  // namespace editroom
