#include "ui/MainWindow.h"

#include "app/Services.h"
#include "persist/RoomDocument.h"
#include "magic/ClaudeBackend.h"
#include "ui/AppSettings.h"
#include "ui/Dialogs.h"
#include "ui/EditOps.h"
#include "ui/ExportDialog.h"
#include "ui/InspectorPanel.h"
#include "ui/LibraryPanel.h"
#include "ui/TabStrip.h"
#include "ui/Icons.h"
#include "ui/Theme.h"
#include "ui/TimelinePanel.h"
#include "ui/ViewerPanel.h"

#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QCoreApplication>
#include <QFile>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProcess>
#include <QPushButton>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace editroom {

MainWindow::MainWindow() {
    setWindowTitle("Editroom");
    resize(1480, 940);
    setMinimumSize(1080, 680);
    setAcceptDrops(true);
    buildActions();
    buildLayout();
    buildMenus();
    wire();
    applyShortcuts();
    syncChecks();
    newTab();
    autosaveTimer_.start(30000);
}

EditorDoc* MainWindow::doc() const { return current_ >= 0 && current_ < docs_.size() ? docs_[current_] : nullptr; }

// ---------------------------------------------------------------------------------------------------------------- actions

void MainWindow::buildActions() {
    for (const ActionDef& d : actionDefs()) {
        auto* a = new QAction(d.label, this);
        a->setObjectName(d.id);
        a->setShortcutContext(Qt::WindowShortcut);
        addAction(a);
        actions_[d.id] = a;
    }
    for (const char* id : {"view.strip", "view.snap", "view.sticky", "view.skim", "view.audio", "view.thumbnails", "view.list", "tool.select", "tool.blade", "play.loop"})
        act(id)->setCheckable(true);
    auto* tools = new QActionGroup(this);
    tools->addAction(act("tool.select"));
    tools->addAction(act("tool.blade"));
    act("tool.select")->setChecked(true);
    auto* lib = new QActionGroup(this);
    lib->addAction(act("view.thumbnails"));
    lib->addAction(act("view.list"));
}

void MainWindow::applyShortcuts() {
    auto& s = AppSettings::instance();
    for (auto it = actions_.begin(); it != actions_.end(); ++it) {
        it.value()->setShortcuts(s.keys(it.key()));
        QString tip = s.keyText(it.key());
        it.value()->setToolTip(tip.isEmpty() ? it.value()->text() : it.value()->text() + "  (" + tip + ")");
    }
}

void MainWindow::syncChecks() {
    auto& s = AppSettings::instance();
    auto set = [&](const char* id, bool on) {
        QAction* a = act(id);
        QSignalBlocker b(a);
        a->setChecked(on);
    };
    set("view.strip", s.strip);
    set("view.snap", s.snap);
    set("view.sticky", s.sticky);
    set("view.skim", s.skim);
    set("view.audio", s.scrubAudio);
    set("view.thumbnails", s.thumbnails);
    set("view.list", !s.thumbnails);
}

void MainWindow::on(const QString& id, std::function<void()> fn) {
    QAction* a = act(id);
    if (a) connect(a, &QAction::triggered, this, [fn](bool) { fn(); });
}

void MainWindow::wire() {
    auto& s = AppSettings::instance();
    connect(&s, &AppSettings::changed, this, [this] {
        applyShortcuts();
        syncChecks();
        // The two pills carry a fixed icon colour (it follows their fill, not the palette): re-tint after a theme change.
        magicButton_->setIcon(Icons::icon(Glyph::Magic, magicButtonText()));
        exportButton_->setIcon(Icons::icon(Glyph::Export, exportButtonText()));
        updateMagic();
        updateTabs();
        if (viewer_) viewer_->setScrubAudio(AppSettings::instance().scrubAudio);
    });
    auto toggle = [this](const char* id, bool AppSettings::*field) {
        connect(act(id), &QAction::toggled, this, [field](bool on) {
            auto& st = AppSettings::instance();
            st.*field = on;
            st.save();
            st.notify();
        });
    };
    toggle("view.strip", &AppSettings::strip);
    toggle("view.snap", &AppSettings::snap);
    toggle("view.sticky", &AppSettings::sticky);
    toggle("view.skim", &AppSettings::skim);
    toggle("view.audio", &AppSettings::scrubAudio);
    connect(act("view.thumbnails"), &QAction::toggled, this, [](bool on) {
        if (!on) return;
        auto& st = AppSettings::instance();
        st.thumbnails = true;
        st.save();
        st.notify();
    });
    connect(act("view.list"), &QAction::toggled, this, [](bool on) {
        if (!on) return;
        auto& st = AppSettings::instance();
        st.thumbnails = false;
        st.save();
        st.notify();
    });
    connect(act("tool.select"), &QAction::toggled, this, [this](bool on) { if (on) timeline_->view()->setTool(TimelineWidget::Tool::select); });
    connect(act("tool.blade"), &QAction::toggled, this, [this](bool on) { if (on) timeline_->view()->setTool(TimelineWidget::Tool::blade); });
    connect(act("play.loop"), &QAction::toggled, this, [this](bool on) { viewer_->setLoop(on); });

    // File
    on("file.new", [this] { newTab(); });
    on("file.open", [this] { openDialog(); });
    on("file.save", [this] { withDoc([this](EditorDoc& d) { save(&d); }); });
    on("file.saveAs", [this] { withDoc([this](EditorDoc& d) { saveAs(&d); }); });
    on("file.import", [this] {
        QStringList files = QFileDialog::getOpenFileNames(this, "Import Media", QString(),
                                                          "Media (*.mp4 *.mov *.m4v *.mkv *.avi *.webm *.mp3 *.wav *.m4a *.aac *.flac *.png *.jpg *.jpeg *.bmp *.gif *.tif *.tiff);;All files (*)");
        if (!files.isEmpty()) importPaths(files);
    });
    on("file.export", [this] { exportDialog(); });
    on("file.close", [this] { closeTab(current_); });
    on("tab.prev", [this] { if (docs_.size() > 1) switchTo((current_ + docs_.size() - 1) % docs_.size()); });
    on("tab.next", [this] { if (docs_.size() > 1) switchTo((current_ + 1) % docs_.size()); });

    // Edit
    on("edit.undo", [this] { withDoc([](EditorDoc& d) { d.undo(); }); });
    on("edit.redo", [this] { withDoc([](EditorDoc& d) { d.redo(); }); });
    on("edit.cut", [this] { withDoc([](EditorDoc& d) { ops::cutClips(d); }); });
    on("edit.copy", [this] { withDoc([](EditorDoc& d) { ops::copyClips(d); }); });
    on("edit.paste", [this] { withDoc([](EditorDoc& d) { ops::pasteClips(d); }); });
    on("edit.duplicate", [this] { withDoc([](EditorDoc& d) { ops::duplicateSelection(d); }); });
    on("edit.selectAll", [this] {
        withDoc([](EditorDoc& d) {
            std::vector<Uuid> ids;
            for (const Clip& c : d.project().clips) ids.push_back(c.id);
            d.select(ids);
        });
    });
    on("edit.delete", [this] { deleteCommand(false); });
    on("edit.rippleDelete", [this] { deleteCommand(true); });
    on("edit.addText", [this] { withDoc([](EditorDoc& d) { ops::addText(d, d.time()); }); });
    on("edit.addSolid", [this] { withDoc([](EditorDoc& d) { ops::addSolid(d, d.time()); }); });
    on("edit.closeGaps", [this] { withDoc([](EditorDoc& d) { ops::closeAllGaps(d); }); });
    on("track.addVideo", [this] { addTrack(true); });
    on("track.addAudio", [this] { addTrack(false); });

    // Clip
    on("clip.split", [this] { withDoc([](EditorDoc& d) { ops::splitAtPlayhead(d); }); });
    on("clip.detach", [this] { withDoc([](EditorDoc& d) { ops::detachAudio(d); }); });
    on("clip.reveal", [this] { revealInMedia(); });
    on("clip.freeze", [this] { withDoc([](EditorDoc& d) { ops::freezeFrame(d); }); });
    on("clip.reverse", [this] { withDoc([](EditorDoc& d) { ops::reverseSelection(d); }); });
    on("clip.copyProps", [this] { withDoc([](EditorDoc& d) { ops::copyProperties(d); }); });
    on("clip.pasteProps", [this] { withDoc([](EditorDoc& d) { ops::pasteProperties(d); }); });
    on("clip.copyGrade", [this] { withDoc([](EditorDoc& d) { ops::copyGrade(d); }); });
    on("clip.pasteGrade", [this] { withDoc([](EditorDoc& d) { ops::pasteGrade(d); }); });
    on("clip.matchSequence", [this] { withDoc([](EditorDoc& d) { ops::matchSequenceToClip(d); }); });
    on("clip.evenOut", [this] { withDoc([](EditorDoc& d) { ops::evenOutLevels(d); }); });
    on("clip.removeFades", [this] { withDoc([](EditorDoc& d) { ops::removeFades(d); }); });

    // Mark
    on("mark.marker", [this] { withDoc([](EditorDoc& d) { ops::addMarker(d); }); });
    on("mark.in", [this] { withDoc([](EditorDoc& d) { ops::markIn(d); }); });
    on("mark.out", [this] { withDoc([](EditorDoc& d) { ops::markOut(d); }); });
    on("mark.clear", [this] { withDoc([](EditorDoc& d) { ops::clearInOut(d); }); });
    on("mark.rippleStart", [this] { withDoc([](EditorDoc& d) { ops::rippleTrimStart(d); }); });
    on("mark.rippleEnd", [this] { withDoc([](EditorDoc& d) { ops::rippleTrimEnd(d); }); });

    // View and playback
    on("view.zoomFit", [this] { timeline_->view()->zoomFit(); });
    on("view.zoomIn", [this] { timeline_->view()->zoomBy(1.25); });
    on("view.zoomOut", [this] { timeline_->view()->zoomBy(0.8); });
    on("view.fullscreen", [this] { setViewerFullscreen(!viewerFull_); });
    on("play.toggle", [this] { viewer_->togglePlay(); });
    on("play.prevEdit", [this] { viewer_->goPreviousEdit(); });
    on("play.nextEdit", [this] { viewer_->goNextEdit(); });
    on("play.prevFrame", [this] { viewer_->stepFrame(-1); });
    on("play.nextFrame", [this] { viewer_->stepFrame(1); });
    on("play.start", [this] { viewer_->goToStart(); });
    on("play.end", [this] { viewer_->goToEnd(); });
    on("app.escape", [this] {
        if (viewerFull_) setViewerFullscreen(false);
        else
            withDoc([](EditorDoc& d) {
                d.captionsSelected = false;
                d.clearSelection();
            });
    });
    on("app.settings", [this] { SettingsDialog(this).exec(); });
    on("app.about", [this] { AboutDialog(this).exec(); });
    on("app.updates", [this] {
        std::string message;
        checkUpdate(&message);
        QMessageBox::information(this, "Check for Updates", QString::fromStdString(message));
    });
    on("magic.open", [this] { showMagic(); });

    connect(&autosaveTimer_, &QTimer::timeout, this, &MainWindow::autosave);
    connect(&queue_, &ExportQueue::changed, this, [this] {
        QString text = queue_.summary();
        pill_->setVisible(!text.isEmpty());
        pill_->setText(text);
    });
}

// ---------------------------------------------------------------------------------------------------------------- layout

void MainWindow::buildLayout() {
    auto* central = new QWidget;
    central->setObjectName("root");
    auto* v = new QVBoxLayout(central);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    auto* bar = new QWidget;
    bar->setFixedHeight(40);
    auto* h = new QHBoxLayout(bar);
    h->setContentsMargins(8, 0, 10, 0);
    h->setSpacing(8);
    tabs_ = new TabStrip;
    h->addWidget(tabs_, 1);
    pill_ = new QToolButton;
    pill_->setPopupMode(QToolButton::InstantPopup);
    pill_->setToolButtonStyle(Qt::ToolButtonTextOnly);
    pill_->setStyleSheet("QToolButton{border-radius:13px;padding:3px 14px;} QToolButton::menu-indicator{image:none;}");
    pill_->hide();
    pillMenu_ = new QMenu(pill_);
    pill_->setMenu(pillMenu_);
    connect(pillMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildExportMenu);
    h->addWidget(pill_);
    magicButton_ = new QPushButton("Magic");
    magicButton_->setObjectName("magic");
    magicButton_->setIcon(Icons::icon(Glyph::Magic, magicButtonText()));
    magicButton_->setIconSize(QSize(16, 16));
    magicButton_->setFixedHeight(30);
    magicButton_->setToolTip("Magic (Ctrl+M)");
    connect(magicButton_, &QPushButton::clicked, this, &MainWindow::showMagic);
    h->addWidget(magicButton_);
    exportButton_ = new QPushButton("Export");
    exportButton_->setObjectName("primary");
    exportButton_->setIcon(Icons::icon(Glyph::Export, exportButtonText()));
    exportButton_->setIconSize(QSize(16, 16));
    exportButton_->setFixedHeight(30);
    exportButton_->setToolTip("Export (Ctrl+E)");
    exportButton_->setDefault(true);
    connect(exportButton_, &QPushButton::clicked, this, [this] { exportDialog(); });
    h->addWidget(exportButton_);
    v->addWidget(bar);

    library_ = new LibraryPanel(actions_);
    library_->setMinimumWidth(190);
    library_->setMaximumWidth(440);
    viewer_ = new ViewerPanel(actions_);
    inspector_ = new InspectorPanel;
    timeline_ = new TimelinePanel(actions_);
    timeline_->setMinimumHeight(170);

    hsplit_ = new QSplitter(Qt::Horizontal);
    hsplit_->setChildrenCollapsible(false);
    hsplit_->addWidget(library_);
    hsplit_->addWidget(viewer_);
    hsplit_->addWidget(inspector_);
    hsplit_->setStretchFactor(0, 0);
    hsplit_->setStretchFactor(1, 1);
    hsplit_->setStretchFactor(2, 0);
    inspector_->setFixedWidth(InspectorPanel::panelWidth);
    viewer_->setMinimumWidth(320);
    hsplit_->setSizes({252, 880, InspectorPanel::panelWidth});

    vsplit_ = new QSplitter(Qt::Vertical);
    vsplit_->setChildrenCollapsible(false);
    vsplit_->addWidget(hsplit_);
    vsplit_->addWidget(timeline_);
    vsplit_->setStretchFactor(0, 3);
    vsplit_->setStretchFactor(1, 2);
    vsplit_->setSizes({560, 340});
    v->addWidget(vsplit_, 1);
    setCentralWidget(central);

    magic_ = new MagicPopover(this);

    connect(tabs_, &TabStrip::currentChanged, this, &MainWindow::switchTo);
    connect(tabs_, &TabStrip::closeRequested, this, [this](int i) { closeTab(i); });
    connect(tabs_, &TabStrip::closeOthersRequested, this, &MainWindow::closeOthers);
    connect(tabs_, &TabStrip::newRequested, this, &MainWindow::newTab);

    connect(library_, &LibraryPanel::skim, this, [this](const Uuid& id, double fraction) {
        EditorDoc* d = doc();
        if (!d) return;
        if (const MediaAsset* a = d->project().asset(id)) viewer_->showSkim(*a, fraction);
    });
    connect(library_, &LibraryPanel::skimEnded, viewer_, &ViewerPanel::clearSkim);
    connect(timeline_->view(), &TimelineWidget::skimRequested, viewer_, &ViewerPanel::skimTimeline);
    connect(timeline_->view(), &TimelineWidget::scrubbed, viewer_, &ViewerPanel::scrubTo);
    connect(timeline_->view(), &TimelineWidget::contextRequested, this, &MainWindow::showTimelineMenu);
    connect(timeline_->view(), &TimelineWidget::renameTrackRequested, this, &MainWindow::renameTrack);
    connect(timeline_->view(), &TimelineWidget::gainTrackRequested, this, &MainWindow::trackGain);
    connect(timeline_->view(), &TimelineWidget::addTrackRequested, this, &MainWindow::addTrack);
    connect(timeline_->view(), &TimelineWidget::trackMenuRequested, this, &MainWindow::showTrackMenu);
    connect(viewer_, &ViewerPanel::fullscreenExitRequested, this, [this] { setViewerFullscreen(false); });
    connect(inspector_, &InspectorPanel::infoRequested, this, [this](const QString& t, const QString& m) { QMessageBox::information(this, t, m); });
}

void MainWindow::buildMenus() {
    auto addAll = [this](QMenu* m, std::initializer_list<const char*> ids) {
        for (const char* id : ids) {
            if (!id) m->addSeparator();
            else m->addAction(act(id));
        }
    };
    QMenu* app = menuBar()->addMenu("Editroom");
    addAll(app, {"app.about", "app.updates", nullptr, "app.settings", nullptr});
    app->addAction("Quit", QKeySequence("Ctrl+Q"), this, &QWidget::close);

    QMenu* file = menuBar()->addMenu("File");
    addAll(file, {"file.new", "file.open"});
    recentMenu_ = file->addMenu("Open Recent");
    addAll(file, {nullptr, "file.import", nullptr, "file.save", "file.saveAs", nullptr, "file.export", nullptr, "file.close"});
    file->addAction("Close Other Tabs", this, [this] { closeOthers(current_); });
    connect(recentMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildRecent);

    QMenu* edit = menuBar()->addMenu("Edit");
    addAll(edit, {"edit.undo", "edit.redo", nullptr, "edit.cut", "edit.copy", "edit.paste", "edit.duplicate", "edit.selectAll", nullptr, "edit.delete", "edit.rippleDelete", nullptr,
                  "edit.addText", "edit.addSolid", nullptr, "edit.closeGaps", nullptr, "track.addVideo", "track.addAudio"});

    QMenu* clip = menuBar()->addMenu("Clip");
    addAll(clip, {"clip.split", "clip.detach", "clip.reveal", nullptr, "clip.freeze", "clip.reverse"});
    QMenu* speed = clip->addMenu("Speed");
    for (int pct : {25, 50, 75, 100, 150, 200, 300, 500, 1000, 3000})
        speed->addAction(QString("%1%").arg(pct), this, [this, pct] { withDoc([pct](EditorDoc& d) { ops::setSpeed(d, pct / 100.0); }); });
    for (bool out : {false, true}) {
        QMenu* t = clip->addMenu(out ? "Transition Out" : "Transition In");
        t->addAction("None", this, [this, out] { withDoc([out](EditorDoc& d) { ops::setTransition(d, std::nullopt, out); }); });
        t->addSeparator();
        struct Kind { const char* name; TransitionKind kind; };
        for (Kind k : {Kind{"Dissolve", TransitionKind::dissolve}, Kind{"Dip to Black", TransitionKind::dipToBlack}, Kind{"Wipe", TransitionKind::wipe}})
            t->addAction(k.name, this, [this, out, kind = k.kind] { withDoc([out, kind](EditorDoc& d) { ops::setTransition(d, kind, out); }); });
    }
    addAll(clip, {nullptr, "clip.evenOut", "clip.removeFades", nullptr, "clip.copyProps", "clip.pasteProps", "clip.copyGrade", "clip.pasteGrade", nullptr, "clip.matchSequence"});

    QMenu* mark = menuBar()->addMenu("Mark");
    addAll(mark, {"mark.marker", nullptr, "mark.in", "mark.out", "mark.clear", nullptr, "mark.rippleStart", "mark.rippleEnd"});

    QMenu* view = menuBar()->addMenu("View");
    addAll(view, {"view.strip", "view.snap", "view.sticky", "view.skim", "view.audio", nullptr, "view.zoomFit", "view.zoomIn", "view.zoomOut", nullptr, "view.thumbnails", "view.list", nullptr,
                  "view.fullscreen", nullptr});
    QMenu* play = view->addMenu("Playback");
    addAll(play, {"play.toggle", "play.prevEdit", "play.nextEdit", "play.prevFrame", "play.nextFrame", "play.loop", "play.start", "play.end"});
    view->addSeparator();
    view->addAction(act("magic.open"));
}

void MainWindow::rebuildRecent() {
    if (!recentMenu_) return;
    recentMenu_->clear();
    for (const QString& path : AppSettings::instance().recent) {
        if (!QFileInfo::exists(path)) continue;
        recentMenu_->addAction(QFileInfo(path).fileName(), this, [this, path] { openProject(path); })->setToolTip(path);
    }
    if (recentMenu_->isEmpty()) recentMenu_->addAction("No Recent Projects")->setEnabled(false);
    else {
        recentMenu_->addSeparator();
        recentMenu_->addAction("Clear Menu", this, [] {
            AppSettings::instance().recent.clear();
            AppSettings::instance().save();
        });
    }
}

void MainWindow::rebuildExportMenu() {
    pillMenu_->clear();
    for (const ExportItem& item : queue_.items()) {
        QString name = QFileInfo(item.path).fileName();
        int id = item.id;
        QString path = item.path;
        switch (item.state) {
        case ExportItem::State::running:
        case ExportItem::State::queued:
            pillMenu_->addAction(QString("%1 — %2").arg(name, item.state == ExportItem::State::running ? QString("%1%").arg((int)(item.progress * 100)) : QString("queued")))->setEnabled(false);
            pillMenu_->addAction("Cancel", this, [this, id] { queue_.cancel(id); });
            break;
        case ExportItem::State::done:
            pillMenu_->addAction(QString("Show %1 in File Manager").arg(name), this, [path] { QProcess::startDetached("explorer.exe", {"/select," + QDir::toNativeSeparators(path)}); });
            break;
        case ExportItem::State::failed:
            pillMenu_->addAction(QString("%1 — failed: %2").arg(name, item.error))->setEnabled(false);
            break;
        case ExportItem::State::cancelled:
            pillMenu_->addAction(QString("%1 — cancelled").arg(name))->setEnabled(false);
            break;
        }
        pillMenu_->addSeparator();
    }
    QAction* clear = pillMenu_->addAction("Clear Finished", this, [this] { queue_.clearFinished(); });
    bool anyFinished = false;
    for (const ExportItem& i : queue_.items())
        if (i.state != ExportItem::State::queued && i.state != ExportItem::State::running) anyFinished = true;
    clear->setEnabled(anyFinished);
}

// ---------------------------------------------------------------------------------------------------------------- tabs / documents

EditorDoc* MainWindow::addDoc() {
    auto* d = new EditorDoc(this);
    docs_.push_back(d);
    connect(d, &EditorDoc::changed, this, [this, d] {
        if (d == doc()) {
            updateActions();
            updateMagic();
        }
        updateTabs();
    });
    connect(d, &EditorDoc::selectionChanged, this, [this, d] {
        if (d == doc()) updateActions();
    });
    connect(d, &EditorDoc::titleChanged, this, [this] {
        updateTabs();
        updateTitle();
    });
    return d;
}

void MainWindow::newTab() {
    addDoc();
    switchTo(docs_.size() - 1);
}

void MainWindow::switchTo(int index) {
    if (index < 0 || index >= docs_.size()) return;
    if (viewer_) viewer_->pause();
    current_ = index;
    EditorDoc* d = docs_[index];
    library_->setDoc(d);
    viewer_->setDoc(d);
    inspector_->setDoc(d);
    timeline_->setDoc(d);
    magic_->setDoc(d);
    updateTabs();
    updateActions();
    updateMagic();
}

bool MainWindow::confirmClose(EditorDoc* d) {
    if (!d->dirty()) return true;
    auto answer = QMessageBox::question(this, "Editroom", QString("Do you want to save the changes to “%1”?").arg(d->title()),
                                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Cancel) return false;
    if (answer == QMessageBox::Save) return save(d);
    return true;
}

bool MainWindow::closeTab(int index) {
    if (index < 0 || index >= docs_.size()) return false;
    EditorDoc* d = docs_[index];
    if (!confirmClose(d)) return false;
    viewer_->pause();
    int wasCurrent = current_;
    docs_.removeAt(index);
    if (docs_.isEmpty()) {
        current_ = -1;
        addDoc();
        switchTo(0);
    } else {
        int next = wasCurrent;
        if (wasCurrent == index) next = std::min(index, (int)docs_.size() - 1);
        else if (wasCurrent > index) next = wasCurrent - 1;
        current_ = -1;
        switchTo(next);
    }
    d->deleteLater();
    return true;
}

void MainWindow::closeOthers(int index) {
    if (index < 0 || index >= docs_.size()) return;
    EditorDoc* keep = docs_[index];
    for (int i = docs_.size() - 1; i >= 0; --i) {
        if (docs_[i] == keep) continue;
        if (!closeTab(i)) break;
    }
    switchTo(docs_.indexOf(keep));
}

void MainWindow::updateTabs() {
    QStringList names;
    QList<bool> dirty;
    for (EditorDoc* d : docs_) {
        names << d->title();
        dirty << d->dirty();
    }
    tabs_->setTabs(names, dirty, current_);
    updateTitle();
}

void MainWindow::updateTitle() {
    EditorDoc* d = doc();
    setWindowTitle(d ? QString("%1%2 — Editroom").arg(d->title(), d->dirty() ? " •" : "") : QString("Editroom"));
}

void MainWindow::updateMagic() {
    auto& s = AppSettings::instance();
    magicButton_->setVisible(s.magicEnabled);
    EditorDoc* d = doc();
    bool media = d && (!d->project().assets.empty() || !d->project().clips.empty());
    magicButton_->setEnabled(media);
    act("magic.open")->setEnabled(s.magicEnabled && media);
    bool clips = d && !d->project().clips.empty();
    exportButton_->setEnabled(clips);
    act("file.export")->setEnabled(clips);
}

void MainWindow::updateActions() {
    EditorDoc* d = doc();
    bool sel = d && ops::hasSelection(*d);
    for (const char* id : {"edit.cut", "edit.copy", "edit.duplicate", "edit.delete", "edit.rippleDelete", "clip.detach", "clip.reveal", "clip.freeze", "clip.reverse", "clip.copyProps",
                           "clip.copyGrade", "clip.matchSequence", "clip.evenOut", "clip.removeFades", "mark.rippleStart", "mark.rippleEnd"})
        act(id)->setEnabled(sel);
    act("clip.pasteProps")->setEnabled(sel && ops::clipboard().properties.has_value());
    act("clip.pasteGrade")->setEnabled(sel && ops::clipboard().grade.has_value());
    act("edit.paste")->setEnabled(d && !ops::clipboard().clips.empty());
    act("clip.split")->setEnabled(d && !d->project().clips.empty());
    act("edit.selectAll")->setEnabled(d && !d->project().clips.empty());
}

void MainWindow::autosave() {
    if (!AppSettings::instance().autosave) return;
    for (EditorDoc* d : docs_)
        if (d->dirty() && d->hasPath()) saveDoc(d, d->path);
}

bool MainWindow::saveDoc(EditorDoc* d, const QString& path) {
    try {
        SavedDocument sd;
        sd.project = d->project();
        sd.project.stampRelativePaths(QFileInfo(path).absolutePath().toStdString());
        saveRoomFile(path.toStdString(), sd);
    } catch (const std::exception& e) {
        QMessageBox::warning(this, "Save", QString("Could not save the project.\n%1").arg(e.what()));
        return false;
    }
    d->path = path;
    d->markSaved();
    AppSettings::instance().addRecent(path);
    updateTabs();
    return true;
}

bool MainWindow::save(EditorDoc* d) { return d->hasPath() ? saveDoc(d, d->path) : saveAs(d); }

bool MainWindow::saveAs(EditorDoc* d) {
    QString start = d->hasPath() ? d->path : QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(d->title() + ".room");
    QString path = QFileDialog::getSaveFileName(this, "Save Project", start, "Editroom project (*.room)");
    if (path.isEmpty()) return false;
    if (!path.endsWith(".room", Qt::CaseInsensitive)) path += ".room";
    return saveDoc(d, path);
}

void MainWindow::openDialog() {
    QString path = QFileDialog::getOpenFileName(this, "Open Project", QString(), "Editroom project (*.room)");
    if (!path.isEmpty()) openProject(path);
}

void MainWindow::openProject(const QString& path) {
    QString canon = QFileInfo(path).absoluteFilePath();
    for (int i = 0; i < docs_.size(); ++i)
        if (docs_[i]->hasPath() && QFileInfo(docs_[i]->path).absoluteFilePath() == canon) {
            switchTo(i);
            return;
        }
    Project project;
    try {
        project = loadRoomFile(canon.toStdString()).project;
    } catch (const std::exception& e) {
        QMessageBox::warning(this, "Open", QString("Could not open “%1”.\n%2").arg(QFileInfo(canon).fileName(), e.what()));
        return;
    }
    int moved = project.resolveMovedMedia(QFileInfo(canon).absolutePath().toStdString());
    EditorDoc* d = doc();
    if (!(d && !d->hasPath() && !d->dirty() && d->project().clips.empty() && d->project().assets.empty())) {
        d = addDoc();
        d->reset(project, canon);
        switchTo(docs_.size() - 1);
    } else {
        d->reset(project, canon);
        switchTo(current_);
    }
    AppSettings::instance().addRecent(canon);
    if (moved > 0) statusBar()->showMessage(QString("%1 media file(s) were found at a new location.").arg(moved), 6000);
}

void MainWindow::importPaths(const QStringList& paths) {
    EditorDoc* d = doc();
    if (!d) return;
    QString problem;
    ops::importFiles(*d, paths, &problem);
    if (!problem.isEmpty()) QMessageBox::warning(this, "Import", problem);
}

void MainWindow::exportDialog() {
    EditorDoc* d = doc();
    if (!d) return;
    if (d->project().clips.empty()) {
        QMessageBox::information(this, "Export", "The timeline is empty.");
        return;
    }
    ExportDialog dlg(d->project(), d->title(), d->time(), this);
    if (dlg.exec() != QDialog::Accepted) return;
    if (!QDir().mkpath(dlg.folder())) {
        QMessageBox::warning(this, "Export", "The export folder cannot be created.");
        return;
    }
    QString path = dlg.path();
    if (QFileInfo::exists(path) && QMessageBox::question(this, "Export", QString("“%1” already exists. Replace it?").arg(QFileInfo(path).fileName())) != QMessageBox::Yes) return;
    std::string name = dlg.fileName().toStdString(), folder = dlg.folder().toStdString();
    const Project& cur = d->project();
    if (cur.exportName != name || cur.exportDir != folder)
        d->edit([&](Project& p) {
            p.exportName = name;
            p.exportDir = folder;
        });
    queue_.enqueue(d->project(), dlg.settings(), path, d->title());
}

void MainWindow::showMagic() {
    if (!AppSettings::instance().magicEnabled) return;
    magic_->setDoc(doc());
    magic_->move(magicButton_->mapToGlobal(QPoint(magicButton_->width() - magic_->width(), magicButton_->height() + 4)));
    magic_->show();
    magic_->raise();
    magic_->activateWindow();
    magic_->focusInput();
}

void MainWindow::setViewerFullscreen(bool on) {
    if (on == viewerFull_) return;
    viewerFull_ = on;
    if (on) {
        viewerIndex_ = hsplit_->indexOf(viewer_);
        viewer_->setParent(nullptr);
        viewer_->addActions(actions_.values());
        viewer_->setFullscreenMode(true);
        viewer_->showFullScreen();
        viewer_->setFocus();
    } else {
        viewer_->setFullscreenMode(false);
        viewer_->showNormal();
        hsplit_->insertWidget(viewerIndex_, viewer_);
        viewer_->show();
        activateWindow();
    }
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (viewerFull_) setViewerFullscreen(false);
    if (queue_.busy() && QMessageBox::question(this, "Editroom", "An export is still running. Quit and cancel it?") != QMessageBox::Yes) {
        e->ignore();
        return;
    }
    for (EditorDoc* d : docs_) {
        if (!confirmClose(d)) {
            e->ignore();
            return;
        }
    }
    queue_.cancelAll();
    viewer_->pause();
    AppSettings::instance().save();
    e->accept();
}

// ---------------------------------------------------------------------------------------------------------------- drag and drop

void MainWindow::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls()) {
        e->acceptProposedAction();
        library_->setDropHint(true);
    }
}

void MainWindow::dragLeaveEvent(QDragLeaveEvent*) { library_->setDropHint(false); }

void MainWindow::dropEvent(QDropEvent* e) {
    library_->setDropHint(false);
    QStringList paths;
    for (const QUrl& u : e->mimeData()->urls())
        if (u.isLocalFile()) paths << u.toLocalFile();
    if (paths.isEmpty()) return;
    e->acceptProposedAction();
    if (paths.size() == 1 && paths[0].endsWith(".room", Qt::CaseInsensitive)) openProject(paths[0]);
    else importPaths(paths);
}

// ---------------------------------------------------------------------------------------------------------------- helpers

void MainWindow::deleteCommand(bool ripple) {
    EditorDoc* d = doc();
    if (!d) return;
    QWidget* f = QApplication::focusWidget();
    if (!ripple && f && library_->isAncestorOf(f) && !library_->selectedAssets().empty() && !ops::hasSelection(*d)) {
        ops::removeAssets(*d, library_->selectedAssets());
        return;
    }
    ops::deleteSelection(*d, ripple);
}

void MainWindow::revealInMedia() {
    EditorDoc* d = doc();
    if (!d) return;
    const Clip* c = d->firstSelected();
    if (!c || !c->assetID) return;
    d->selectedAsset = c->assetID;
    d->selectedAssets = {*c->assetID};
    d->libraryFolder.reset();
    emit d->selectionChanged();
}

void MainWindow::loadDemo() {
    EditorDoc* d = doc();
    if (!d) return;
    std::vector<Uuid> ids;
    for (const MediaAsset& a : d->project().assets) ids.push_back(a.id);
    if (!ids.empty()) {
        ops::addAssets(*d, ids, 0);
        ops::addText(*d, 1.0);
    } else {
        ops::addSolid(*d, 0);
        ops::addText(*d, 1.0);
        ops::addSolid(*d, 5.0);
    }
    d->seek(1.5);
}

bool MainWindow::saveScreenshot(const QString& path) { return grab().save(path); }

int MainWindow::applyAnswerFile(const QString& path) {
    EditorDoc* d = doc();
    QFile f(path);
    if (!d || !f.open(QIODevice::ReadOnly)) return -1;
    QByteArray text = f.readAll();
    ClaudeRequest req = buildClaudeRequest(d->project(), d->selection, d->time(), "test");
    Project copy = d->project();
    MagicResult r = applyClaudeAnswer(copy, req, text.toStdString());
    qWarning("%s", r.note.c_str());
    if (r.changed) d->edit([&](Project& p) { p = copy; });
    return (int)d->project().clips.size();
}

void MainWindow::exportQuick(const QString& path) {
    EditorDoc* d = doc();
    if (!d || d->project().clips.empty()) QCoreApplication::exit(2);
    connect(&queue_, &ExportQueue::changed, this, [this] {
        if (queue_.busy()) return;
        bool ok = !queue_.items().empty() && queue_.items().back().state == ExportItem::State::done;
        if (!ok && !queue_.items().empty()) qWarning("export failed: %s", qPrintable(queue_.items().back().error));
        QCoreApplication::exit(ok ? 0 : 1);
    });
    ExportSettings s;
    s.format = path.endsWith(".wav") ? ExportSettings::Format::wav : path.endsWith(".fcpxml") ? ExportSettings::Format::fcpxml : ExportSettings::Format::mp4;
    queue_.enqueue(d->project(), s, path, d->title());
}

void MainWindow::screenshotDialog(const QString& name, const QString& path) {
    QDialog* dlg = nullptr;
    if (name == "export" && doc()) dlg = new ExportDialog(doc()->project(), doc()->title(), doc()->time(), this);
    else if (name == "settings") dlg = new SettingsDialog(this);
    else if (name == "about") dlg = new AboutDialog(this);
    else if (name == "magic") {
        showMagic();
        dlg = magic_;
    }
    if (!dlg) return;
    dlg->show();
    QTimer::singleShot(600, this, [dlg, path] {
        dlg->grab().save(path);
        QCoreApplication::exit(0);
    });
}

}  // namespace editroom
