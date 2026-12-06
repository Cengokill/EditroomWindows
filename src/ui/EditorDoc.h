#pragma once

#include "core/History.h"
#include "play/Playback.h"

#include <QObject>
#include <QString>

#include <algorithm>
#include <functional>
#include <vector>

namespace editroom {

// One open project (one tab): the editable project with its undo history, the playhead and the selection.
class EditorDoc : public QObject {
    Q_OBJECT
public:
    explicit EditorDoc(QObject* parent = nullptr);

    History history;
    Playback playback;
    QString path;
    std::vector<Uuid> selection;           // selected clips
    std::optional<Uuid> selectedAsset;     // selected library item
    std::vector<Uuid> selectedAssets;
    bool captionsSelected = false;
    std::optional<Uuid> libraryFolder;

    const Project& project() const { return history.current(); }
    QString title() const;
    bool dirty() const { return dirty_; }
    bool hasPath() const { return !path.isEmpty(); }

    void edit(const std::function<void(Project&)>& body);   // one undo step
    void live(const std::function<void(Project&)>& body);   // drag: no undo step until commitLive()
    void relive(const std::function<void(Project&)>& body);  // restart from the pre-drag state, then apply
    void commitLive();
    void discardLive();
    bool undo();
    bool redo();
    void markSaved();
    void reset(const Project& p, const QString& newPath);

    bool isSelected(const Uuid& id) const { return std::find(selection.begin(), selection.end(), id) != selection.end(); }
    void select(const std::vector<Uuid>& ids);
    void toggle(const Uuid& id);
    void clearSelection();
    const Clip* firstSelected() const;
    std::vector<Uuid> selectionWithLinks() const;

    void seek(double t);
    void advance(double seconds);  // playback tick
    double time() const { return playback.time(); }

signals:
    void changed();                 // the project changed (edit, undo, redo, load)
    void selectionChanged();
    void timeChanged(double t);     // playhead moved
    void titleChanged();

private:
    void touch();
    bool dirty_ = false;
    Project saved_;
    bool liveActive_ = false;
};

}  // namespace editroom
