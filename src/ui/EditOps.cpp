#include "ui/EditOps.h"

#include "media/Decoder.h"
#include "ui/MediaServices.h"

#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <cmath>
#include <map>

namespace editroom {
namespace ops {
namespace {

bool contains(const std::vector<Uuid>& v, const Uuid& id) { return std::find(v.begin(), v.end(), id) != v.end(); }

const QStringList kMediaExt = {"mp4", "mov", "m4v", "mkv", "webm", "mxf", "avi", "wmv", "mpg", "mpeg", "ts", "mts", "m2ts", "flv", "3gp", "wav",
                               "mp3", "m4a", "aac", "flac", "ogg", "opus", "aif", "aiff", "png", "jpg", "jpeg", "bmp", "gif", "tif", "tiff", "webp", "heic"};

Uuid freeVideoTrack(const Project& p) { return p.videoTracks.empty() ? Uuid{} : p.videoTracks.front().id; }

std::optional<MediaAsset> probeAsset(const QString& path) {
    std::string file = path.toStdString();
    if (!pathAllowed(file)) return std::nullopt;
    auto probed = probeMedia(file, nullptr);
    if (!probed) return std::nullopt;
    MediaAsset asset;
    asset.path = QDir::toNativeSeparators(path).toStdString();
    asset.name = QFileInfo(path).fileName().toStdString();
    asset.duration = probed->duration;
    asset.width = probed->width;
    asset.height = probed->height;
    asset.fps = probed->fps;
    asset.hasAudio = probed->hasAudio;
    QString ext = QFileInfo(path).suffix().toLower();
    static const QStringList stills = {"png", "jpg", "jpeg", "bmp", "gif", "tif", "tiff", "webp", "heic"};
    if (!probed->hasVideo) asset.kind = MediaKind::audio;
    else if (stills.contains(ext)) asset.kind = MediaKind::image;
    else asset.kind = MediaKind::video;
    return asset;
}

double snapFps(double fps) {
    static const double standard[] = {23.976, 24, 25, 29.97, 30, 48, 50, 59.94, 60, 100, 119.88, 120};
    double best = 30, diff = 1e9;
    for (double s : standard)
        if (std::abs(s - fps) < diff) {
            diff = std::abs(s - fps);
            best = s;
        }
    return best;
}

// Places one library item. Returns the end time.
double placeAsset(Project& p, const MediaAsset& asset, double at, const std::optional<Uuid>& track, std::vector<Uuid>& created) {
    double length = asset.kind == MediaKind::image ? 5 : std::max(Project::minClip, asset.duration);
    if (asset.kind == MediaKind::audio) {
        Clip a;
        a.assetID = asset.id;
        a.kind = ClipKind::audio;
        const Track* dest = track ? p.track(*track) : nullptr;
        a.trackID = dest && dest->kind == TrackKind::audio ? *track : p.audioTracks.front().id;
        a.start = at;
        a.duration = length;
        created.push_back(a.id);
        p.placeClip(a);
        return at + length;
    }
    Clip v;
    v.assetID = asset.id;
    v.kind = asset.kind == MediaKind::image ? ClipKind::image : ClipKind::video;
    const Track* dest = track ? p.track(*track) : nullptr;
    v.trackID = dest && dest->kind == TrackKind::video ? *track : freeVideoTrack(p);
    v.start = at;
    v.duration = length;
    if (asset.hasAudio && asset.kind == MediaKind::video) {
        Uuid link = Uuid::create();
        v.linkID = link;
        Clip a;
        a.assetID = asset.id;
        a.kind = ClipKind::audio;
        a.trackID = p.audioTracks.front().id;
        a.start = at;
        a.duration = length;
        a.linkID = link;
        created.push_back(v.id);
        created.push_back(a.id);
        p.placeClip(v);
        p.placeClip(a);
    } else {
        created.push_back(v.id);
        p.placeClip(v);
    }
    return at + length;
}

std::vector<Uuid> underPlayhead(const Project& p, double t) {
    std::vector<Uuid> ids;
    for (const Clip& c : p.clips)
        if (t > c.start && t < c.end() && !p.isLocked(c.trackID)) ids.push_back(c.id);
    return ids;
}

}  // namespace

Clipboard& clipboard() {
    static Clipboard c;
    return c;
}

bool hasSelection(const EditorDoc& doc) { return !doc.selection.empty(); }

bool selectionHasVisual(const EditorDoc& doc) {
    for (const Uuid& id : doc.selection) {
        int i = doc.project().indexOf(id);
        if (i >= 0 && doc.project().clips[i].kind != ClipKind::audio) return true;
    }
    return false;
}

bool selectionHasAudio(const EditorDoc& doc) {
    for (const Uuid& id : doc.selection) {
        int i = doc.project().indexOf(id);
        if (i >= 0 && doc.project().clips[i].kind == ClipKind::audio) return true;
    }
    return false;
}

QStringList importFiles(EditorDoc& doc, const QStringList& paths, QString* problem) {
    QStringList added, failed;
    std::vector<MediaAsset> assets;
    std::vector<MediaFolder> folders;
    auto known = [&](const QString& path) {
        std::string native = QDir::toNativeSeparators(path).toStdString();
        for (auto& a : doc.project().assets)
            if (a.path == native) return true;
        for (auto& a : assets)
            if (a.path == native) return true;
        return false;
    };
    std::function<void(const QString&, bool)> take = [&](const QString& path, bool fromFolder) {
        QFileInfo info(path);
        if (info.isDir()) {
            MediaFolder folder;
            folder.path = QDir::toNativeSeparators(info.absoluteFilePath()).toStdString();
            folder.name = info.fileName().toStdString();
            bool have = false;
            if (doc.project().folders)
                for (auto& f : *doc.project().folders) have = have || f.path == folder.path;
            for (auto& f : folders) have = have || f.path == folder.path;
            if (!have) folders.push_back(folder);
            QDir dir(path);
            for (const QFileInfo& entry : dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) take(entry.absoluteFilePath(), true);
            return;
        }
        if (fromFolder && !kMediaExt.contains(info.suffix().toLower())) return;
        if (known(path)) return;
        if (auto asset = probeAsset(path)) {
            assets.push_back(*asset);
            added << path;
        } else failed << info.fileName();
    };
    for (const QString& path : paths) take(path, false);
    if (!assets.empty() || !folders.empty()) {
        doc.edit([&](Project& p) {
            bool firstVideo = std::none_of(p.assets.begin(), p.assets.end(), [](const MediaAsset& a) { return a.kind == MediaKind::video; });
            for (auto& a : assets) {
                if (firstVideo && a.kind == MediaKind::video && !p.settingsLocked && a.width > 0 && a.height > 0) {
                    p.width = a.width;
                    p.height = a.height;
                    if (a.fps > 1) p.fps = snapFps(a.fps);
                    firstVideo = false;
                }
                p.assets.push_back(a);
            }
            if (!folders.empty()) {
                if (!p.folders) p.folders = std::vector<MediaFolder>{};
                for (auto& f : folders) p.folders->push_back(f);
            }
        });
    }
    for (auto& a : assets) MediaServices::get().ensure(a);
    if (problem && !failed.isEmpty()) *problem = "These files could not be read: " + failed.join(", ");
    return added;
}

void removeAssets(EditorDoc& doc, const std::vector<Uuid>& ids) {
    if (ids.empty()) return;
    doc.edit([&](Project& p) {
        for (const Uuid& id : ids) {
            const MediaAsset* a = p.asset(id);
            if (!a) continue;
            // A file that lives in a watched folder is hidden instead, so a rescan does not bring it back.
            if (p.folders)
                for (auto& f : *p.folders)
                    if (a->path.rfind(f.path, 0) == 0) {
                        if (!p.hiddenMedia) p.hiddenMedia = std::vector<std::string>{};
                        p.hiddenMedia->push_back(a->path);
                        break;
                    }
            p.clips.erase(std::remove_if(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.assetID == id; }), p.clips.end());
            p.assets.erase(std::remove_if(p.assets.begin(), p.assets.end(), [&](const MediaAsset& x) { return x.id == id; }), p.assets.end());
        }
    });
}

void relocateAsset(EditorDoc& doc, const Uuid& id, const QString& newPath) {
    auto probed = probeAsset(newPath);
    if (!probed) return;
    doc.edit([&](Project& p) {
        if (auto* a = p.asset(id)) {
            a->path = probed->path;
            a->relativePath.reset();
            a->playablePath.reset();
            a->duration = probed->duration;
            a->width = probed->width;
            a->height = probed->height;
        }
    });
    MediaServices::get().forget(id);
    if (auto* a = doc.project().asset(id)) MediaServices::get().ensure(*a);
}

void reloadAsset(EditorDoc& doc, const Uuid& id) {
    const MediaAsset* current = doc.project().asset(id);
    if (!current) return;
    auto probed = probeAsset(QString::fromStdString(current->path));
    MediaServices::get().forget(id);
    if (probed) {
        doc.edit([&](Project& p) {
            if (auto* a = p.asset(id)) {
                a->duration = probed->duration;
                a->width = probed->width;
                a->height = probed->height;
                a->fps = probed->fps;
                a->hasAudio = probed->hasAudio;
            }
        });
    }
    if (auto* a = doc.project().asset(id)) MediaServices::get().ensure(*a);
}

void matchSequenceToAsset(EditorDoc& doc, const MediaAsset& asset) {
    if (asset.kind == MediaKind::audio || asset.width <= 0 || asset.height <= 0) return;
    doc.edit([&](Project& p) {
        p.width = asset.width;
        p.height = asset.height;
        if (asset.fps > 1) p.fps = snapFps(asset.fps);
        p.settingsLocked = true;
    });
}

std::vector<Uuid> addAssets(EditorDoc& doc, const std::vector<Uuid>& assets, double at, const std::optional<Uuid>& track) {
    std::vector<Uuid> created;
    doc.edit([&](Project& p) {
        double t = at;
        for (const Uuid& id : assets) {
            const MediaAsset* a = p.asset(id);
            if (!a) continue;
            MediaAsset copy = *a;
            t = placeAsset(p, copy, t, track, created);
        }
    });
    doc.select(created);
    return created;
}

std::vector<Uuid> placeAssetIn(Project& p, const Uuid& asset, double at, const std::optional<Uuid>& track) {
    std::vector<Uuid> created;
    if (const MediaAsset* a = p.asset(asset)) {
        MediaAsset copy = *a;
        placeAsset(p, copy, at, track, created);
    }
    return created;
}

void addText(EditorDoc& doc, double at, const std::optional<Uuid>& track) {
    Clip c;
    c.kind = ClipKind::text;
    c.start = at;
    c.duration = 3;
    c.text.string = "Text";
    c.fadeIn = 0.2;
    c.fadeOut = 0.2;
    doc.edit([&](Project& p) {
        const Track* dest = track ? p.track(*track) : nullptr;
        c.trackID = dest && dest->kind == TrackKind::video ? *track : p.videoTracks.back().id;
        p.placeClip(c);
    });
    doc.select({c.id});
}

void addSolid(EditorDoc& doc, double at, const std::optional<Uuid>& track) {
    Clip c;
    c.kind = ClipKind::solid;
    c.start = at;
    c.duration = 5;
    c.color = Rgba{0.12, 0.12, 0.14, 1};
    doc.edit([&](Project& p) {
        const Track* dest = track ? p.track(*track) : nullptr;
        c.trackID = dest && dest->kind == TrackKind::video ? *track : p.videoTracks.back().id;
        p.placeClip(c);
    });
    doc.select({c.id});
}

void splitClipAt(EditorDoc& doc, const Uuid& clip, double t) {
    std::vector<Uuid> ids{clip};
    int i = doc.project().indexOf(clip);
    if (i >= 0 && doc.project().clips[i].linkID)
        for (const Clip& c : doc.project().clips)
            if (c.linkID == doc.project().clips[i].linkID && c.id != clip) ids.push_back(c.id);
    doc.edit([&](Project& p) { p.split(ids, t); });
}

void splitAtPlayhead(EditorDoc& doc) {
    double t = doc.project().snapFrame(doc.time());
    std::vector<Uuid> ids = doc.selection.empty() ? underPlayhead(doc.project(), t) : doc.selectionWithLinks();
    if (ids.empty()) return;
    doc.edit([&](Project& p) { p.split(ids, t); });
}

void deleteSelection(EditorDoc& doc, bool ripple) {
    if (doc.selection.empty()) return;
    auto ids = doc.selection;
    doc.edit([&](Project& p) { p.removeClips(ids, ripple); });
    doc.select({});
}

void duplicateSelection(EditorDoc& doc) {
    if (doc.selection.empty()) return;
    std::vector<Uuid> created;
    doc.edit([&](Project& p) {
        std::vector<Uuid> done;
        for (const Uuid& id : doc.selection) {
            int i = p.indexOf(id);
            if (i < 0 || contains(done, id)) continue;
            if (p.clips[i].linkID)
                for (const Clip& c : p.clips)
                    if (c.linkID == p.clips[i].linkID) done.push_back(c.id);
            double at = p.clips[i].end();
            Uuid n = p.duplicateClip(id, at);
            created.push_back(n);
        }
    });
    doc.select(created);
}

void detachAudio(EditorDoc& doc) {
    if (doc.selection.empty()) return;
    auto ids = doc.selection;
    doc.edit([&](Project& p) {
        for (const Uuid& id : ids) p.detachAudio(id);
    });
}

void freezeFrame(EditorDoc& doc) {
    const double hold = 2.0;
    double t = doc.project().snapFrame(doc.time());
    std::vector<Uuid> targets;
    for (const Uuid& id : doc.selection) {
        int i = doc.project().indexOf(id);
        if (i < 0) continue;
        const Clip& c = doc.project().clips[i];
        if ((c.kind == ClipKind::video || c.kind == ClipKind::image) && t > c.start && t < c.end()) targets.push_back(id);
    }
    if (targets.empty())
        for (const Clip& c : doc.project().clips)
            if ((c.kind == ClipKind::video || c.kind == ClipKind::image) && t > c.start && t < c.end() && !doc.project().isLocked(c.trackID)) targets.push_back(c.id);
    if (targets.empty()) return;
    doc.edit([&](Project& p) {
        for (const Uuid& id : targets) {
            int i = p.indexOf(id);
            if (i < 0) continue;
            Clip left = p.clips[i];
            double src = left.sourceTime(t);
            auto created = p.split({id}, t);
            // Everything on this track from the cut onward moves later to make room.
            for (Clip& c : p.clips)
                if (c.trackID == left.trackID && c.start >= t - 1e-6 && c.id != id) c.start += hold;
            Clip freeze = left;
            freeze.id = Uuid::create();
            freeze.linkID.reset();
            freeze.freeze = true;
            freeze.sourceStart = src;
            freeze.start = t;
            freeze.duration = hold;
            freeze.fadeIn = freeze.fadeOut = 0;
            freeze.ramp.reset();
            freeze.transitionIn.reset();
            p.clips.push_back(freeze);
        }
    });
}

void reverseSelection(EditorDoc& doc) {
    auto ids = doc.selectionWithLinks();
    if (ids.empty()) return;
    doc.edit([&](Project& p) {
        for (const Uuid& id : ids) {
            int i = p.indexOf(id);
            if (i < 0 || !usesSource(p.clips[i].kind)) continue;
            p.clips[i].reversed = p.clips[i].playsBackwards() ? std::optional<bool>{} : std::optional<bool>{true};
        }
    });
}

void setSpeed(EditorDoc& doc, double speed) {
    auto ids = doc.selectionWithLinks();
    if (ids.empty()) return;
    doc.edit([&](Project& p) { p.setSpeed(ids, speed); });
}

void setTransition(EditorDoc& doc, std::optional<TransitionKind> kind, bool out) {
    auto ids = doc.selection;
    doc.edit([&](Project& p) {
        for (const Uuid& id : ids) {
            int i = p.indexOf(id);
            if (i < 0) continue;
            int target = i;
            if (out) {
                // A transition out is the next clip's transition in, when the two touch.
                target = -1;
                for (int j = 0; j < (int)p.clips.size(); ++j)
                    if (p.clips[j].trackID == p.clips[i].trackID && std::abs(p.clips[j].start - p.clips[i].end()) < 1e-3) target = j;
                if (target < 0) continue;
            }
            if (p.clips[target].kind == ClipKind::audio) continue;
            if (!kind) p.clips[target].transitionIn.reset();
            else p.clips[target].transitionIn = Transition{*kind, std::min(0.5, p.clips[target].duration / 2)};
        }
    });
}

void evenOutLevels(EditorDoc& doc) {
    auto ids = doc.selection;
    doc.edit([&](Project& p) {
        for (const Uuid& id : ids) {
            int i = p.indexOf(id);
            if (i < 0 || p.clips[i].kind != ClipKind::audio || !p.clips[i].assetID) continue;
            auto wf = MediaServices::get().waveform(*p.clips[i].assetID);
            if (!wf) continue;
            double db = envelopeDb(*wf, p.clips[i].sourceStart, p.clips[i].sourceLength());
            if (db < -100) continue;
            p.clips[i].gainDB = clampd(-18 - db, -24, 24);
        }
    });
}

void removeFades(EditorDoc& doc) {
    auto ids = doc.selection;
    doc.edit([&](Project& p) {
        for (const Uuid& id : ids) {
            int i = p.indexOf(id);
            if (i < 0) continue;
            p.clips[i].fadeIn = p.clips[i].fadeOut = 0;
            p.clips[i].fadeInCurve.reset();
            p.clips[i].fadeOutCurve.reset();
        }
    });
}

void copyClips(EditorDoc& doc) {
    auto& cb = clipboard();
    cb.clips.clear();
    for (const Uuid& id : doc.selection) {
        int i = doc.project().indexOf(id);
        if (i >= 0) cb.clips.push_back(doc.project().clips[i]);
    }
}

void cutClips(EditorDoc& doc) {
    copyClips(doc);
    deleteSelection(doc, false);
}

void pasteClips(EditorDoc& doc) {
    auto& cb = clipboard();
    if (cb.clips.empty()) return;
    double minStart = 1e300;
    for (auto& c : cb.clips) minStart = std::min(minStart, c.start);
    double offset = doc.project().snapFrame(doc.time()) - minStart;
    std::vector<Uuid> created;
    doc.edit([&](Project& p) {
        std::map<Uuid, Uuid> links;
        for (Clip c : cb.clips) {
            c.id = Uuid::create();
            c.start += offset;
            if (c.linkID) {
                auto it = links.find(*c.linkID);
                if (it == links.end()) it = links.emplace(*c.linkID, Uuid::create()).first;
                c.linkID = it->second;
            }
            if (!p.track(c.trackID)) c.trackID = trackKindOf(c.kind) == TrackKind::audio ? p.audioTracks.front().id : p.videoTracks.front().id;
            created.push_back(c.id);
            p.placeClip(c);
        }
    });
    doc.select(created);
}

void copyProperties(EditorDoc& doc) {
    if (const Clip* c = doc.firstSelected()) clipboard().properties = *c;
}

void pasteProperties(EditorDoc& doc) {
    auto& cb = clipboard();
    if (!cb.properties || doc.selection.empty()) return;
    Clip src = *cb.properties;
    auto ids = doc.selection;
    doc.edit([&](Project& p) {
        for (const Uuid& id : ids) {
            int i = p.indexOf(id);
            if (i < 0) continue;
            Clip& c = p.clips[i];
            c.grade = src.grade;
            c.hueSaturation = src.hueSaturation;
            c.levels = src.levels;
            c.mask = src.mask;
            c.greenScreen = src.greenScreen;
            c.dropShadow = src.dropShadow;
            c.voiceIsolation = src.voiceIsolation;
            if (c.isTransformable() && src.isTransformable()) c.transform = src.transform;
            c.fadeIn = std::min(src.fadeIn, c.duration);
            c.fadeOut = std::min(src.fadeOut, c.duration - c.fadeIn);
            c.fadeInCurve = src.fadeInCurve;
            c.fadeOutCurve = src.fadeOutCurve;
            c.gainDB = src.gainDB;
            c.transitionIn = src.transitionIn;
        }
    });
}

void copyGrade(EditorDoc& doc) {
    if (const Clip* c = doc.firstSelected()) clipboard().grade = *c;
}

void pasteGrade(EditorDoc& doc) {
    auto& cb = clipboard();
    if (!cb.grade || doc.selection.empty()) return;
    Clip src = *cb.grade;
    auto ids = doc.selection;
    doc.edit([&](Project& p) {
        for (const Uuid& id : ids) {
            int i = p.indexOf(id);
            if (i < 0 || p.clips[i].kind == ClipKind::audio) continue;
            p.clips[i].grade = src.grade;
            p.clips[i].hueSaturation = src.hueSaturation;
            p.clips[i].levels = src.levels;
        }
    });
}

void rippleTrimStart(EditorDoc& doc) {
    double t = doc.project().snapFrame(doc.time());
    std::vector<Uuid> ids = doc.selection.empty() ? underPlayhead(doc.project(), t) : doc.selectionWithLinks();
    if (ids.empty()) return;
    doc.edit([&](Project& p) {
        for (const Uuid& id : ids) {
            int i = p.indexOf(id);
            if (i < 0 || p.isLocked(p.clips[i].trackID)) continue;
            Clip& c = p.clips[i];
            if (!(t > c.start + 1e-6 && t < c.end() - 1e-6)) continue;
            double old = c.start, removed = t - c.start;
            Uuid track = c.trackID;
            c.trimHead(t);
            c.start = old;
            for (Clip& other : p.clips)
                if (other.trackID == track && other.id != id && other.start >= old + 1e-6) other.start = std::max(0.0, other.start - removed);
        }
    });
}

void rippleTrimEnd(EditorDoc& doc) {
    double t = doc.project().snapFrame(doc.time());
    std::vector<Uuid> ids = doc.selection.empty() ? underPlayhead(doc.project(), t) : doc.selectionWithLinks();
    if (ids.empty()) return;
    doc.edit([&](Project& p) {
        for (const Uuid& id : ids) {
            int i = p.indexOf(id);
            if (i < 0 || p.isLocked(p.clips[i].trackID)) continue;
            Clip& c = p.clips[i];
            if (!(t > c.start + 1e-6 && t < c.end() - 1e-6)) continue;
            double oldEnd = c.end(), removed = oldEnd - t;
            Uuid track = c.trackID;
            c.trimTail(t);
            for (Clip& other : p.clips)
                if (other.trackID == track && other.id != id && other.start >= oldEnd - 1e-6) other.start = std::max(0.0, other.start - removed);
        }
    });
}

void closeAllGaps(EditorDoc& doc) {
    doc.edit([&](Project& p) {
        for (auto& t : p.videoTracks) p.closeGaps(t.id);
        for (auto& t : p.audioTracks) p.closeGaps(t.id);
    });
}

void deleteGap(EditorDoc& doc, const Uuid& track, double t) {
    doc.edit([&](Project& p) {
        double gapStart = 0, gapEnd = 1e300;
        for (const Clip& c : p.clips) {
            if (c.trackID != track) continue;
            if (c.end() <= t + 1e-6) gapStart = std::max(gapStart, c.end());
            if (c.start >= t - 1e-6) gapEnd = std::min(gapEnd, c.start);
        }
        if (gapEnd > 1e200) return;
        double length = gapEnd - gapStart;
        for (Clip& c : p.clips)
            if (c.trackID == track && c.start >= gapEnd - 1e-6) c.start -= length;
    });
}

void matchSequenceToClip(EditorDoc& doc) {
    const Clip* c = doc.firstSelected();
    if (!c || !c->assetID) return;
    if (const MediaAsset* a = doc.project().asset(c->assetID)) matchSequenceToAsset(doc, *a);
}

void addMarker(EditorDoc& doc) {
    double t = doc.time();
    doc.edit([&](Project& p) { p.addMarker(t, "", Marker::Tint::yellow); });
}

void markIn(EditorDoc& doc) {
    double t = doc.project().snapFrame(doc.time());
    auto out = doc.project().outPoint;
    if (out && *out <= t) out.reset();
    doc.edit([&](Project& p) { p.setInOut(t, out); });
}

void markOut(EditorDoc& doc) {
    double t = doc.project().snapFrame(doc.time());
    auto in = doc.project().inPoint;
    if (in && *in >= t) in.reset();
    doc.edit([&](Project& p) { p.setInOut(in, t); });
}

void clearInOut(EditorDoc& doc) {
    if (!doc.project().inPoint && !doc.project().outPoint) return;
    doc.edit([&](Project& p) { p.setInOut(std::nullopt, std::nullopt); });
}

double previousEdit(const Project& p, double t) {
    double best = 0;
    for (const Clip& c : p.clips) {
        if (c.start < t - 1e-3) best = std::max(best, c.start);
        if (c.end() < t - 1e-3) best = std::max(best, c.end());
    }
    return best;
}

double nextEdit(const Project& p, double t) {
    double best = p.duration();
    for (const Clip& c : p.clips) {
        if (c.start > t + 1e-3) best = std::min(best, c.start);
        if (c.end() > t + 1e-3) best = std::min(best, c.end());
    }
    return best;
}

}  // namespace ops
}  // namespace editroom
