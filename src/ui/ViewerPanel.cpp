#include "ui/ViewerPanel.h"

#include "ui/AppSettings.h"
#include "ui/AudioEngine.h"
#include "ui/EditOps.h"
#include "ui/MediaServices.h"
#include "ui/RenderWorker.h"
#include "ui/Icons.h"
#include "ui/Theme.h"

#include <QAction>
#include <QDateTime>
#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

namespace editroom {

// Scrub strip over the transport buttons: playhead, In/Out range and markers.
class SeekBar : public QWidget {
public:
    std::function<void(double)> onSeek;
    std::function<void()> onBegin;
    EditorDoc* doc = nullptr;
    SeekBar() { setFixedHeight(14); setCursor(Qt::PointingHandCursor); }

protected:
    double timeAt(double x) const {
        double total = std::max(0.001, doc->project().duration());
        return clampd((x - 6) / std::max(1.0, width() - 12.0), 0, 1) * total;
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (!doc) return;
        if (onBegin) onBegin();
        if (onSeek) onSeek(timeAt(e->position().x()));
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (doc && (e->buttons() & Qt::LeftButton) && onSeek) onSeek(timeAt(e->position().x()));
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const Palette& pal = themePalette();
        QRectF track(6, height() / 2.0 - 2, width() - 12, 4);
        p.setPen(Qt::NoPen);
        p.setBrush(pal.border);
        p.drawRoundedRect(track, 2, 2);
        if (!doc) return;
        double total = std::max(0.001, doc->project().duration());
        auto x = [&](double t) { return track.left() + clampd(t / total, 0, 1) * track.width(); };
        const Project& project = doc->project();
        if (project.inPoint || project.outPoint) {
            double a = project.inPoint ? x(*project.inPoint) : track.left();
            double b = project.outPoint ? x(*project.outPoint) : track.right();
            p.setBrush(pal.accent.darker(150));
            p.drawRect(QRectF(a, track.top(), std::max(2.0, b - a), track.height()));
        }
        if (project.markers)
            for (const Marker& m : *project.markers) {
                p.setBrush(QColor::fromRgb(Marker::hex(m.tint)));
                p.drawRect(QRectF(x(m.time) - 1, 1, 2, height() - 2));
            }
        p.setBrush(pal.text);
        p.drawRoundedRect(QRectF(x(doc->time()) - 3, 1, 6, height() - 2), 2, 2);
    }
};

// Two stereo bars: grey, yellow above -12 dB, red above -3 dB, and a clip lamp at the top.
class LevelMeter : public QWidget {
public:
    LevelMeter() { setFixedSize(92, 22); }
    void setLevels(float l, float r) {
        left_ = l;
        right_ = r;
        if (l >= 0.999f) clipL_ = 25;
        if (r >= 0.999f) clipR_ = 25;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const Palette& pal = themePalette();
        auto bar = [&](QRectF r, float level, int& clip) {
            p.setPen(Qt::NoPen);
            p.setBrush(pal.field);
            p.drawRoundedRect(r, 3, 3);
            double db = level > 1e-5 ? 20 * std::log10(level) : -90;
            double frac = clampd((db + 60) / 60, 0, 1);
            QRectF fill(r.left(), r.top(), (r.width() - 8) * frac, r.height());
            // Segments coloured by level
            double w12 = (r.width() - 8) * (48.0 / 60.0), w3 = (r.width() - 8) * (57.0 / 60.0);
            p.setBrush(QColor("#7A7A76"));
            p.drawRect(QRectF(fill.left(), fill.top(), std::min(fill.width(), w12), fill.height()));
            if (fill.width() > w12) {
                p.setBrush(QColor("#F5C542"));
                p.drawRect(QRectF(fill.left() + w12, fill.top(), std::min(fill.width(), w3) - w12, fill.height()));
            }
            if (fill.width() > w3) {
                p.setBrush(QColor("#E5484D"));
                p.drawRect(QRectF(fill.left() + w3, fill.top(), fill.width() - w3, fill.height()));
            }
            p.setBrush(clip > 0 ? QColor("#FF3B30") : pal.border);
            p.drawRect(QRectF(r.right() - 7, r.top(), 7, r.height()));
            if (clip > 0) --clip;
        };
        bar(QRectF(0, 2, width(), 8), left_, clipL_);
        bar(QRectF(0, 12, width(), 8), right_, clipR_);
    }

private:
    float left_ = 0, right_ = 0;
    int clipL_ = 0, clipR_ = 0;
};

ViewerPanel::ViewerPanel(const QMap<QString, QAction*>& actions, QWidget* parent) : QWidget(parent), actions_(actions) {
    setFocusPolicy(Qt::StrongFocus);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    picture_ = new PreviewWidget;
    root->addWidget(picture_, 1);

    bar_ = new QWidget;
    bar_->setFixedHeight(84);
    auto* col = new QVBoxLayout(bar_);
    col->setContentsMargins(12, 6, 12, 8);
    col->setSpacing(4);
    seek_ = new SeekBar;
    col->addWidget(seek_);
    auto* row = new QHBoxLayout;
    row->setSpacing(6);
    timecode_ = new QLineEdit("00:00:00:00");
    timecode_->setFixedWidth(104);
    timecode_->setAlignment(Qt::AlignCenter);
    timecode_->setToolTip("Timecode — type a time and press Return");
    QFont mono("Consolas", 11);
    timecode_->setFont(mono);
    duration_ = new QLabel("/ 00:00:00:00");
    duration_->setFont(mono);
    duration_->setStyleSheet(QString("color:%1;").arg(themePalette().dim.name()));
    row->addWidget(timecode_);
    row->addWidget(duration_);
    row->addStretch();
    auto mk = [&](const QString& id, Glyph glyph, const QString& tip) {
        auto* b = new QToolButton;
        b->setObjectName("transport");
        b->setIcon(Icons::icon(glyph));
        b->setIconSize(QSize(18, 18));
        b->setToolTip(tip + (actions_.contains(id) ? "  (" + AppSettings::instance().keyText(id) + ")" : ""));
        b->setFixedSize(34, 34);
        QObject::connect(b, &QToolButton::clicked, this, [this, id] {
            if (QAction* a = actions_.value(id)) a->trigger();
        });
        return b;
    };
    row->addWidget(mk("play.prevEdit", Glyph::PrevEdit, "Previous Edit"));
    row->addWidget(mk("play.prevFrame", Glyph::PrevFrame, "Previous Frame"));
    playButton_ = mk("play.toggle", Glyph::Play, "Play / Pause");
    playButton_->setObjectName("transportPlay");
    playButton_->setIcon(Icons::icon(Glyph::Play, Qt::white));
    playButton_->setIconSize(QSize(22, 22));
    playButton_->setFixedSize(40, 40);
    row->addWidget(playButton_);
    row->addWidget(mk("play.nextFrame", Glyph::NextFrame, "Next Frame"));
    row->addWidget(mk("play.nextEdit", Glyph::NextEdit, "Next Edit"));
    row->addStretch();
    loopButton_ = new QToolButton;
    loopButton_->setObjectName("transport");
    loopButton_->setIcon(Icons::icon(Glyph::Loop));
    loopButton_->setIconSize(QSize(18, 18));
    loopButton_->setCheckable(true);
    loopButton_->setToolTip("Loop (L)");
    loopButton_->setFixedSize(34, 34);
    row->addWidget(loopButton_);
    meter_ = new LevelMeter;
    row->addWidget(meter_);
    zoom_ = new QComboBox;
    zoom_->addItems({"Fit", "25%", "50%", "100%", "200%"});
    zoom_->setFixedWidth(70);
    zoom_->setToolTip("Viewer zoom");
    row->addWidget(zoom_);
    fullscreenButton_ = new QToolButton;
    fullscreenButton_->setObjectName("transport");
    fullscreenButton_->setIcon(Icons::icon(Glyph::Fullscreen));
    fullscreenButton_->setIconSize(QSize(18, 18));
    fullscreenButton_->setFixedSize(34, 34);
    fullscreenButton_->setToolTip("Full Screen (F)");
    row->addWidget(fullscreenButton_);
    col->addLayout(row);
    root->addWidget(bar_);

    connect(loopButton_, &QToolButton::toggled, this, [this](bool on) { loop_ = on; });
    connect(fullscreenButton_, &QToolButton::clicked, this, [this] {
        if (QAction* a = actions_.value("view.fullscreen")) a->trigger();
    });
    connect(zoom_, &QComboBox::currentIndexChanged, this, [this](int i) {
        static const double z[] = {0, 0.25, 0.5, 1, 2};
        picture_->setZoom(z[std::clamp(i, 0, 4)]);
    });
    connect(timecode_, &QLineEdit::editingFinished, this, [this] {
        if (!doc_) return;
        bool ok = false;
        double t = parseTimecode(timecode_->text(), doc_->project().fps, AppSettings::instance().smpteTimecode, &ok);
        if (ok) doc_->seek(doc_->project().snapFrame(t));
        updateTimecode();
        timecode_->clearFocus();
    });
    seek_->onBegin = [this] { pause(); };
    seek_->onSeek = [this](double t) { scrubTo(t); };

    worker_ = new RenderWorker(this);
    connect(worker_, &RenderWorker::rendered, this, [this](quint64 id, QImage image, bool) {
        if (id < shownId_ || image.isNull()) return;  // a newer picture was already shown
        shownId_ = id;
        picture_->setImage(image);
    });
    renderTimer_.setSingleShot(true);
    renderTimer_.setInterval(0);
    connect(&renderTimer_, &QTimer::timeout, this, &ViewerPanel::renderNow);
    // After a fast (keyframe) picture while scrubbing, draw the exact frame once the playhead rests.
    refineTimer_.setSingleShot(true);
    refineTimer_.setInterval(120);
    connect(&refineTimer_, &QTimer::timeout, this, [this] {
        forceExact_ = true;
        renderNow();
        forceExact_ = false;
    });
    ticker_.setInterval(15);
    connect(&ticker_, &QTimer::timeout, this, &ViewerPanel::tick);
    meterTimer_.setInterval(33);
    connect(&meterTimer_, &QTimer::timeout, this, [this] {
        AudioEngine::get().poll();
        float l, r;
        AudioEngine::get().levels(l, r);
        meter_->setLevels(l, r);
    });
    meterTimer_.start();
    connect(&AppSettings::instance(), &AppSettings::changed, this, [this] { updateTimecode(); });
    connect(&MediaServices::get(), &MediaServices::assetReady, this, [this] { refresh(); });

    // Direct manipulation
    connect(picture_, &PreviewWidget::moveBegan, this, [this] { manipulating_ = true; });
    connect(picture_, &PreviewWidget::moved, this, [this](double x, double y) {
        if (!doc_ || doc_->selection.empty()) return;
        auto ids = doc_->selection;
        doc_->relive([&](Project& p) {
            for (const Uuid& id : ids) {
                int i = p.indexOf(id);
                if (i < 0) continue;
                Clip& c = p.clips[i];
                if (c.kind == ClipKind::text) {
                    c.text.x = x;
                    c.text.y = y;
                } else if (c.isTransformable()) {
                    if (!c.transform) c.transform = ClipTransform{};
                    c.transform->x = x;
                    c.transform->y = y;
                    c.transform->xMove.reset();
                    c.transform->yMove.reset();
                }
            }
        });
    });
    connect(picture_, &PreviewWidget::scaled, this, [this](double factor) {
        if (!doc_ || doc_->selection.empty()) return;
        auto ids = doc_->selection;
        doc_->relive([&](Project& p) {
            for (const Uuid& id : ids) {
                int i = p.indexOf(id);
                if (i < 0 || !p.clips[i].isTransformable()) continue;
                Clip& c = p.clips[i];
                if (!c.transform) c.transform = ClipTransform{};
                c.transform->scale = clampd(c.transform->scale * factor, ClipTransform::scaleMin, ClipTransform::scaleMax);
                c.transform->zoom.reset();
            }
        });
    });
    connect(picture_, &PreviewWidget::manipulationEnded, this, [this] {
        manipulating_ = false;
        if (doc_) doc_->commitLive();
    });
    connect(picture_, &PreviewWidget::maskBegan, this, [this] { manipulating_ = true; });
    connect(picture_, &PreviewWidget::maskChanged, this, [this](const ClipMask& m) {
        if (!doc_ || doc_->selection.empty()) return;
        auto ids = doc_->selection;
        doc_->relive([&](Project& p) {
            for (const Uuid& id : ids) {
                int i = p.indexOf(id);
                if (i >= 0 && p.clips[i].mask) p.clips[i].mask = m;
            }
        });
    });
    connect(picture_, &PreviewWidget::maskEnded, this, [this] {
        manipulating_ = false;
        if (doc_) doc_->commitLive();
    });
}

void ViewerPanel::setDoc(EditorDoc* doc) {
    pause();
    if (doc_) doc_->disconnect(this);
    doc_ = doc;
    seek_->doc = doc;
    snapshotDirty_ = true;
    if (doc_) {
        connect(doc_, &EditorDoc::changed, this, &ViewerPanel::onDocChanged);
        connect(doc_, &EditorDoc::selectionChanged, this, [this] {
            updateManipulation();
            refresh();
        });
        connect(doc_, &EditorDoc::timeChanged, this, [this](double) {
            updateTimecode();
            seek_->update();
            if (!playing_) refresh();
        });
        AudioEngine::get().setProject(doc_->project());
    }
    updateTimecode();
    updateManipulation();
    refresh();
}

void ViewerPanel::onDocChanged() {
    snapshotDirty_ = true;
    AudioEngine::get().setProject(doc_->project());
    for (const MediaAsset& a : doc_->project().assets) MediaServices::get().ensure(a);
    picture_->setSequence(doc_->project().width, doc_->project().height);
    updateTimecode();
    updateManipulation();
    seek_->update();
    if (!playing_) refresh();
}

void ViewerPanel::updateManipulation() {
    if (!doc_) return;
    const Clip* c = doc_->selection.size() >= 1 ? doc_->firstSelected() : nullptr;
    if (c && c->kind == ClipKind::text) picture_->setManipulable(1, c->text.x, c->text.y, 1);
    else if (c && c->isTransformable()) picture_->setManipulable(2, c->transform ? c->transform->x : 0, c->transform ? c->transform->y : 0, c->transform ? c->transform->scale : 1);
    else picture_->setManipulable(0, 0, 0, 1);
    picture_->setMask(c && c->mask && !playing_ ? c->mask : std::nullopt);
}

void ViewerPanel::updateTimecode() {
    if (!doc_) return;
    const Project& p = doc_->project();
    bool smpte = AppSettings::instance().smpteTimecode;
    if (!timecode_->hasFocus()) timecode_->setText(formatTimecode(doc_->time(), p.fps, smpte));
    duration_->setText("/ " + formatTimecode(p.duration(), p.fps, smpte));
}

void ViewerPanel::refresh() {
    if (!renderTimer_.isActive()) renderTimer_.start();
}

void ViewerPanel::renderNow() {
    if (!doc_) return;
    const Project& project = doc_->project();
    picture_->setSequence(project.width, project.height);
    picture_->setEmpty(project.clips.empty() && project.assets.empty());
    int width = std::clamp((int)(picture_->frameRect().width() * devicePixelRatioF()), 480, 1280);
    if (playing_) width = std::min(width, 960);  // playback favours smoothness; the still picture is full size
    // While the worker is still busy with the previous request the playhead is being dragged faster than
    // exact frames can be made: show keyframes now and the exact frame when it rests.
    const bool fast = !playing_ && !forceExact_ && worker_->busy();
    RenderWorker::Request request;
    request.width = width;
    request.fast = fast;
    if (skimAsset_) {
        const MediaAsset* a = project.asset(skimAsset_);
        if (a) {
            request.skim = *a;
            request.t = skimTime_;
            picture_->setSkimLabel(QString::fromStdString(a->name), formatTimecode(skimTime_, a->fps > 1 ? a->fps : project.fps, AppSettings::instance().smpteTimecode));
            worker_->submit(std::move(request));
            if (fast) refineTimer_.start();
            return;
        }
    }
    double t = skimTime_ >= 0 ? skimTime_ : doc_->time();
    if (skimTime_ >= 0) picture_->setSkimLabel("Sequence", formatTimecode(t, project.fps, AppSettings::instance().smpteTimecode));
    else picture_->clearSkimLabel();
    // The project is copied once per change while playing, and per request otherwise (cheap, and always current).
    if (!snapshot_ || snapshotDirty_ || !playing_) {
        snapshot_ = std::make_shared<const Project>(project);
        snapshotDirty_ = false;
    }
    request.project = snapshot_;
    request.t = t;
    worker_->submit(std::move(request));
    if (fast) refineTimer_.start();
}

void ViewerPanel::showSkim(const MediaAsset& asset, double fraction) {
    skimAsset_ = asset.id;
    skimTime_ = clampd(fraction, 0, 1) * std::max(0.0, asset.duration - 0.05);
    if (asset.kind == MediaKind::audio) return;
    if (!playing_) refresh();
}

void ViewerPanel::clearSkim() {
    if (!skimAsset_ && skimTime_ < 0) return;
    skimAsset_.reset();
    skimTime_ = -1;
    refresh();
}

void ViewerPanel::skimTimeline(double t) {
    if (playing_ || manipulating_) return;
    skimAsset_.reset();
    skimTime_ = t;
    refresh();
}

void ViewerPanel::play() {
    if (!doc_ || playing_ || doc_->project().duration() <= 0) return;
    clearSkim();
    snapshotDirty_ = true;
    lastFrameIndex_ = -1;
    double end = doc_->project().outPoint.value_or(doc_->project().duration());
    if (doc_->time() >= end - 1e-3) doc_->seek(doc_->project().inPoint.value_or(0));
    doc_->playback.play();
    playing_ = true;
    AudioEngine::get().setProject(doc_->project());
    AudioEngine::get().start(doc_->time());
    clock_.start();
    ticker_.start();
    updateManipulation();
    playButton_->setIcon(Icons::icon(Glyph::Pause, Qt::white));
    emit playingChanged(true);
}

void ViewerPanel::pause() {
    if (!playing_) return;
    playing_ = false;
    ticker_.stop();
    if (doc_) doc_->playback.pause();
    AudioEngine::get().stop();
    playButton_->setIcon(Icons::icon(Glyph::Play, Qt::white));
    updateManipulation();
    refresh();
    emit playingChanged(false);
}

void ViewerPanel::togglePlay() {
    if (playing_) pause();
    else play();
}

void ViewerPanel::tick() {
    if (!doc_ || !playing_) return;
    double dt = clock_.restart() / 1000.0;
    dt = std::min(dt, 0.25);
    const Project& p = doc_->project();
    double end = (loop_ && p.outPoint) ? *p.outPoint : p.duration();
    doc_->advance(dt);
    if (doc_->time() >= end - 1e-6) {
        if (loop_) {
            doc_->seek(p.inPoint.value_or(0));
            doc_->playback.play();
            AudioEngine::get().start(doc_->time());
        } else {
            doc_->seek(end);
            pause();
            return;
        }
    }
    if (!doc_->playback.playing() && playing_) {
        pause();
        return;
    }
    // One picture per project frame: the 15 ms tick is finer than the frame rate.
    long long frame = (long long)std::floor(doc_->time() * std::max(1.0, p.fps) + 1e-6);
    if (frame == lastFrameIndex_) return;
    lastFrameIndex_ = frame;
    renderNow();
}

void ViewerPanel::setLoop(bool on) {
    loop_ = on;
    loopButton_->setChecked(on);
}

void ViewerPanel::stepFrame(int frames) {
    if (!doc_) return;
    pause();
    double fps = doc_->project().fps;
    doc_->seek(std::clamp(doc_->project().snapFrame(doc_->time()) + frames / fps, 0.0, std::max(0.0, doc_->project().duration())));
}

void ViewerPanel::goToStart() {
    if (!doc_) return;
    bool was = playing_;
    doc_->seek(0);
    if (was) AudioEngine::get().start(0);
}
void ViewerPanel::goToEnd() {
    if (!doc_) return;
    pause();
    doc_->seek(doc_->project().duration());
}
void ViewerPanel::goPreviousEdit() {
    if (!doc_) return;
    bool was = playing_;
    doc_->seek(ops::previousEdit(doc_->project(), doc_->time()));
    if (was) AudioEngine::get().start(doc_->time());
}
void ViewerPanel::goNextEdit() {
    if (!doc_) return;
    bool was = playing_;
    doc_->seek(ops::nextEdit(doc_->project(), doc_->time()));
    if (was) AudioEngine::get().start(doc_->time());
}

void ViewerPanel::scrubTo(double t) {
    if (!doc_) return;
    pause();
    t = doc_->project().snapFrame(clampd(t, 0, std::max(0.0, doc_->project().duration())));
    doc_->seek(t);
    if (scrubAudio_ && AppSettings::instance().scrubAudio) {
        qint64 now = QDateTime::currentMSecsSinceEpoch() & 0x7fffffff;
        if ((int)now - lastScrubMs_ > 140 || (int)now < lastScrubMs_) {
            lastScrubMs_ = (int)now;
            AudioEngine::get().scrub(t);
        }
    }
}

void ViewerPanel::setFullscreenMode(bool on) {
    fullscreen_ = on;
    fullscreenButton_->setToolTip(on ? "Exit Full Screen (Esc)" : "Full Screen (F)");
}

void ViewerPanel::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape && fullscreen_) {
        emit fullscreenExitRequested();
        return;
    }
    QWidget::keyPressEvent(e);
}

}  // namespace editroom
