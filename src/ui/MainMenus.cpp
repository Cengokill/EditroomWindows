// Context menus of the timeline: clips, gaps, empty lanes, the ruler, track headers and the captions row.
#include "ui/AppSettings.h"
#include "ui/EditOps.h"
#include "ui/MainWindow.h"
#include "ui/TimelinePanel.h"

#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>

namespace editroom {
namespace {

Track* findTrack(Project& p, const Uuid& id) {
    for (Track& t : p.videoTracks)
        if (t.id == id) return &t;
    for (Track& t : p.audioTracks)
        if (t.id == id) return &t;
    return nullptr;
}

QString trackLabel(const Project& p, const Uuid& id) {
    const Track* t = p.track(id);
    if (!t) return {};
    if (!t->name.empty()) return QString::fromStdString(t->name);
    const auto& list = t->kind == TrackKind::video ? p.videoTracks : p.audioTracks;
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].id == id) return QString("%1%2").arg(t->kind == TrackKind::video ? "V" : "A").arg(i + 1);
    return {};
}

}  // namespace

void MainWindow::addTrack(bool video) {
    withDoc([video](EditorDoc& d) { d.edit([video](Project& p) { p.addTrack(video ? TrackKind::video : TrackKind::audio); }); });
}

void MainWindow::renameTrack(const Uuid& track) {
    EditorDoc* d = doc();
    if (!d) return;
    QString current = trackLabel(d->project(), track);
    bool ok = false;
    QString name = QInputDialog::getText(this, "Rename Track", "Track name", QLineEdit::Normal, current, &ok);
    if (!ok) return;
    d->edit([&](Project& p) {
        if (Track* t = findTrack(p, track)) t->name = name.trimmed().toStdString();
    });
}

void MainWindow::trackGain(const Uuid& track) {
    EditorDoc* d = doc();
    if (!d) return;
    const Track* t = d->project().track(track);
    if (!t) return;
    bool ok = false;
    double db = QInputDialog::getDouble(this, "Track Level", QString("Level of %1 (dB)").arg(trackLabel(d->project(), track)), t->gainDB, -60, 24, 1, &ok);
    if (!ok) return;
    d->edit([&](Project& p) {
        if (Track* x = findTrack(p, track)) x->gainDB = db;
    });
}

void MainWindow::showTrackMenu(const QPoint& global, const Uuid& trackId) {
    EditorDoc* d = doc();
    if (!d) return;
    const Project& project = d->project();
    const Track* t = project.track(trackId);
    if (!t) return;
    QMenu menu(this);
    menu.addAction("Rename Track…", this, [this, trackId] { renameTrack(trackId); });
    if (t->kind == TrackKind::audio) {
        menu.addAction("Track Level…", this, [this, trackId] { trackGain(trackId); });
        QMenu* duck = menu.addMenu("Duck Under");
        bool any = false;
        for (const Track& other : project.audioTracks) {
            if (other.id == trackId) continue;
            any = true;
            QMenu* sub = duck->addMenu(trackLabel(project, other.id));
            Uuid otherId = other.id;
            for (int db : {-6, -9, -12, -15, -18, -24}) {
                QAction* a = sub->addAction(QString("%1 dB").arg(db), this, [this, trackId, otherId, db] {
                    withDoc([&](EditorDoc& doc) {
                        doc.edit([&](Project& p) {
                            if (Track* x = findTrack(p, trackId)) {
                                x->duckUnder = otherId;
                                x->duckDB = db;
                            }
                        });
                    });
                });
                a->setCheckable(true);
                a->setChecked(t->duckUnder == otherId && (int)t->duckDB == db);
            }
        }
        if (!any) duck->setEnabled(false);
        if (t->duckUnder)
            menu.addAction("Stop Ducking", this, [this, trackId] {
                withDoc([&](EditorDoc& doc) {
                    doc.edit([&](Project& p) {
                        if (Track* x = findTrack(p, trackId)) x->duckUnder.reset();
                    });
                });
            });
    }
    menu.addAction("Close All Gaps on Track", this, [this, trackId] { withDoc([&](EditorDoc& doc) { doc.edit([&](Project& p) { p.closeGaps(trackId); }); }); });
    menu.addSeparator();
    menu.addAction("Add Video Track", this, [this] { addTrack(true); });
    menu.addAction("Add Audio Track", this, [this] { addTrack(false); });
    int sameKind = (int)(t->kind == TrackKind::video ? project.videoTracks.size() : project.audioTracks.size());
    QAction* remove = menu.addAction("Remove Track", this, [this, trackId] {
        withDoc([&](EditorDoc& doc) {
            bool used = false;
            for (const Clip& c : doc.project().clips)
                if (c.trackID == trackId) used = true;
            if (used && QMessageBox::question(this, "Remove Track", "This track contains clips. Remove it and its clips?") != QMessageBox::Yes) return;
            doc.edit([&](Project& p) { p.removeTrack(trackId); });
        });
    });
    remove->setEnabled(sameKind > 1);
    menu.exec(global);
}

void MainWindow::showTimelineMenu(const TimelineContext& ctx) {
    EditorDoc* d = doc();
    if (!d) return;
    const Project& project = d->project();
    QMenu menu(this);
    Uuid track = ctx.track;
    double time = ctx.time;

    switch (ctx.where) {
    case TimelineContext::Where::clip: {
        if (!d->isSelected(ctx.clip)) d->select({ctx.clip});
        Uuid clip = ctx.clip;
        menu.addAction("Split", this, [this, clip, time] { withDoc([&](EditorDoc& doc) { ops::splitClipAt(doc, clip, time); }); });
        menu.addAction(act("clip.detach"));
        menu.addAction(act("clip.reveal"));
        menu.addSeparator();
        menu.addAction(act("clip.freeze"));
        menu.addAction(act("clip.reverse"));
        QMenu* speed = menu.addMenu("Speed");
        for (int pct : {25, 50, 75, 100, 150, 200, 300, 500, 1000, 3000})
            speed->addAction(QString("%1%").arg(pct), this, [this, pct] { withDoc([pct](EditorDoc& doc) { ops::setSpeed(doc, pct / 100.0); }); });
        for (bool out : {false, true}) {
            QMenu* t = menu.addMenu(out ? "Transition Out" : "Transition In");
            t->addAction("None", this, [this, out] { withDoc([out](EditorDoc& doc) { ops::setTransition(doc, std::nullopt, out); }); });
            t->addSeparator();
            struct Kind { const char* name; TransitionKind kind; };
            for (Kind k : {Kind{"Dissolve", TransitionKind::dissolve}, Kind{"Dip to Black", TransitionKind::dipToBlack}, Kind{"Wipe", TransitionKind::wipe}})
                t->addAction(k.name, this, [this, out, kind = k.kind] { withDoc([out, kind](EditorDoc& doc) { ops::setTransition(doc, kind, out); }); });
        }
        menu.addSeparator();
        menu.addAction(act("clip.evenOut"));
        QAction* captions = menu.addAction("Add Captions…");
        captions->setEnabled(false);
        captions->setToolTip("Needs a speech recognition model, which this Windows build does not include yet.");
        menu.addAction(act("clip.removeFades"));
        menu.addSeparator();
        menu.addAction(act("clip.copyProps"));
        menu.addAction(act("clip.pasteProps"));
        menu.addAction(act("clip.copyGrade"));
        menu.addAction(act("clip.pasteGrade"));
        menu.addAction(act("clip.matchSequence"));
        menu.addSeparator();
        menu.addAction(act("edit.cut"));
        menu.addAction(act("edit.copy"));
        menu.addAction(act("edit.duplicate"));
        menu.addSeparator();
        menu.addAction(act("edit.delete"));
        menu.addAction(act("edit.rippleDelete"));
        break;
    }
    case TimelineContext::Where::gap:
        menu.addAction("Delete Gap", this, [this, track, time] { withDoc([&](EditorDoc& doc) { ops::deleteGap(doc, track, time); }); });
        menu.addAction("Close All Gaps on Track", this, [this, track] { withDoc([&](EditorDoc& doc) { doc.edit([&](Project& p) { p.closeGaps(track); }); }); });
        break;
    case TimelineContext::Where::lane:
        menu.addAction("Paste", this, [this, time] {
            withDoc([&](EditorDoc& doc) {
                doc.seek(time);
                ops::pasteClips(doc);
            });
        })->setEnabled(!ops::clipboard().clips.empty());
        menu.addAction("Add Text Here", this, [this, track, time] { withDoc([&](EditorDoc& doc) { ops::addText(doc, time, track); }); });
        menu.addAction("Add Solid Here", this, [this, track, time] { withDoc([&](EditorDoc& doc) { ops::addSolid(doc, time, track); }); });
        menu.addSeparator();
        menu.addAction("Add Marker Here", this, [this, time] { withDoc([&](EditorDoc& doc) { doc.edit([&](Project& p) { p.addMarker(time, "", Marker::Tint::yellow); }); }); });
        menu.addAction("Close All Gaps on Track", this, [this, track] { withDoc([&](EditorDoc& doc) { doc.edit([&](Project& p) { p.closeGaps(track); }); }); });
        break;
    case TimelineContext::Where::ruler: {
        menu.addAction("Add Marker Here", this, [this, time] { withDoc([&](EditorDoc& doc) { doc.edit([&](Project& p) { p.addMarker(time, "", Marker::Tint::yellow); }); }); });
        menu.addAction("Mark In Here", this, [this, time] { withDoc([&](EditorDoc& doc) { doc.edit([&](Project& p) { p.setInOut(time, p.outPoint); }); }); });
        menu.addAction("Mark Out Here", this, [this, time] { withDoc([&](EditorDoc& doc) { doc.edit([&](Project& p) { p.setInOut(p.inPoint, time); }); }); });
        QAction* clear = menu.addAction("Clear In/Out", this, [this] { withDoc([](EditorDoc& doc) { ops::clearInOut(doc); }); });
        clear->setEnabled(project.inPoint || project.outPoint);
        if (project.markers && !project.markers->empty()) {
            menu.addSeparator();
            double reach = 10.0 / std::max(1.0, timeline_->view()->pps());
            for (const Marker& m : *project.markers) {
                if (std::abs(m.time - time) > reach) continue;
                Uuid id = m.id;
                QString label = m.name.empty() ? QString("Marker") : QString::fromStdString(m.name);
                menu.addAction(QString("Rename “%1”…").arg(label), this, [this, id] {
                    withDoc([&](EditorDoc& doc) {
                        bool ok = false;
                        QString current;
                        for (const Marker& mm : *doc.project().markers)
                            if (mm.id == id) current = QString::fromStdString(mm.name);
                        QString name = QInputDialog::getText(this, "Marker", "Marker name", QLineEdit::Normal, current, &ok);
                        if (!ok) return;
                        doc.edit([&](Project& p) {
                            for (Marker& mm : *p.markers)
                                if (mm.id == id) mm.name = name.toStdString();
                        });
                    });
                });
                menu.addAction(QString("Delete “%1”").arg(label), this, [this, id] { withDoc([&](EditorDoc& doc) { doc.edit([&](Project& p) { p.deleteMarkers({id}, false); }); }); });
            }
            menu.addAction("Delete All Markers", this, [this] { withDoc([&](EditorDoc& doc) { doc.edit([&](Project& p) { p.deleteMarkers({}, true); }); }); });
        }
        break;
    }
    case TimelineContext::Where::header:
        showTrackMenu(ctx.global, track);
        return;
    case TimelineContext::Where::captions: {
        bool hidden = project.captions && project.captions->hidden;
        menu.addAction(hidden ? "Show Captions" : "Hide Captions", this, [this, hidden] {
            withDoc([&](EditorDoc& doc) {
                doc.edit([&](Project& p) {
                    CaptionTrack c = p.captions.value_or(CaptionTrack{});
                    c.hidden = !hidden;
                    p.captions = c;
                });
            });
        });
        menu.addAction("Caption Style", this, [this] {
            withDoc([](EditorDoc& doc) {
                doc.captionsSelected = true;
                doc.clearSelection();
                emit doc.selectionChanged();
            });
        });
        QAction* gen = menu.addAction("Generate Captions…");
        gen->setEnabled(false);
        gen->setToolTip("Needs a speech recognition model, which this Windows build does not include yet.");
        break;
    }
    }
    if (!menu.isEmpty()) menu.exec(ctx.global);
}

}  // namespace editroom
