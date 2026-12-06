#include "ui/EditorDoc.h"

#include <QFileInfo>

namespace editroom {

EditorDoc::EditorDoc(QObject* parent) : QObject(parent) {
    playback.setProject(&history.current());
    saved_ = history.current();
}

QString EditorDoc::title() const { return path.isEmpty() ? QStringLiteral("Untitled") : QFileInfo(path).completeBaseName(); }

void EditorDoc::touch() {
    bool now = !(history.current() == saved_);
    bool flip = now != dirty_;
    dirty_ = now;
    // Drop selection entries whose clips are gone.
    selection.erase(std::remove_if(selection.begin(), selection.end(), [&](const Uuid& id) { return project().indexOf(id) < 0; }), selection.end());
    emit changed();
    if (flip) emit titleChanged();
}

void EditorDoc::edit(const std::function<void(Project&)>& body) {
    history.mutate(body);
    touch();
}

void EditorDoc::live(const std::function<void(Project&)>& body) {
    history.live(body);
    liveActive_ = true;
    touch();
}

void EditorDoc::relive(const std::function<void(Project&)>& body) {
    if (liveActive_) history.discardLive();
    history.live(body);
    liveActive_ = true;
    touch();
}

void EditorDoc::commitLive() {
    if (!liveActive_) return;
    liveActive_ = false;
    history.commitLive();
    touch();
}

void EditorDoc::discardLive() {
    if (!liveActive_) return;
    liveActive_ = false;
    history.discardLive();
    touch();
}

bool EditorDoc::undo() {
    bool ok = history.undo();
    if (ok) touch();
    return ok;
}

bool EditorDoc::redo() {
    bool ok = history.redo();
    if (ok) touch();
    return ok;
}

void EditorDoc::markSaved() {
    saved_ = history.current();
    dirty_ = false;
    emit titleChanged();
}

void EditorDoc::reset(const Project& p, const QString& newPath) {
    history = History{p};
    path = newPath;
    selection.clear();
    selectedAsset.reset();
    selectedAssets.clear();
    playback.setProject(&history.current());
    playback.pause();
    playback.seek(0);
    saved_ = history.current();
    dirty_ = false;
    emit changed();
    emit selectionChanged();
    emit timeChanged(0);
    emit titleChanged();
}

void EditorDoc::select(const std::vector<Uuid>& ids) {
    selection = ids;
    if (!ids.empty()) captionsSelected = false;
    emit selectionChanged();
}

void EditorDoc::toggle(const Uuid& id) {
    auto it = std::find(selection.begin(), selection.end(), id);
    if (it == selection.end()) selection.push_back(id);
    else selection.erase(it);
    captionsSelected = false;
    emit selectionChanged();
}

void EditorDoc::clearSelection() {
    if (selection.empty() && !captionsSelected) return;
    selection.clear();
    captionsSelected = false;
    emit selectionChanged();
}

const Clip* EditorDoc::firstSelected() const {
    for (const Uuid& id : selection) {
        int i = project().indexOf(id);
        if (i >= 0) return &project().clips[i];
    }
    return nullptr;
}

std::vector<Uuid> EditorDoc::selectionWithLinks() const {
    std::vector<Uuid> out = selection;
    for (const Uuid& id : selection) {
        int i = project().indexOf(id);
        if (i < 0 || !project().clips[i].linkID) continue;
        for (const Clip& c : project().clips)
            if (c.linkID == project().clips[i].linkID && std::find(out.begin(), out.end(), c.id) == out.end()) out.push_back(c.id);
    }
    return out;
}

void EditorDoc::seek(double t) {
    playback.seek(std::max(0.0, t));
    emit timeChanged(playback.time());
}

void EditorDoc::advance(double seconds) {
    playback.advance(seconds);
    emit timeChanged(playback.time());
}

}  // namespace editroom
