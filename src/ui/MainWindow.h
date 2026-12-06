#pragma once

#include "ui/EditorDoc.h"
#include "ui/ExportQueue.h"
#include "ui/TimelineWidget.h"

#include <QList>
#include <QMainWindow>
#include <QMap>
#include <QTimer>

class QAction;
class QMenu;
class QPushButton;
class QSplitter;
class QToolButton;

namespace editroom {

class InspectorPanel;
class LibraryPanel;
class MagicPopover;
class TabStrip;
class TimelinePanel;
class ViewerPanel;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    void openProject(const QString& path);
    void importPaths(const QStringList& paths);
    void loadDemo();
    bool saveScreenshot(const QString& path);
    int applyAnswerFile(const QString& path);  // verification aid: applies a Claude answer, returns the clip count
    void exportQuick(const QString& path);                          // command-line export, exits when done
    void screenshotDialog(const QString& name, const QString& path);  // verification aid

protected:
    void closeEvent(QCloseEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dragLeaveEvent(QDragLeaveEvent*) override;
    void dropEvent(QDropEvent*) override;

private:
    EditorDoc* doc() const;
    EditorDoc* addDoc();
    void switchTo(int index);
    void newTab();
    bool closeTab(int index);
    void closeOthers(int index);
    bool confirmClose(EditorDoc* d);
    bool saveDoc(EditorDoc* d, const QString& path);
    bool save(EditorDoc* d);
    bool saveAs(EditorDoc* d);
    void openDialog();
    void exportDialog();
    void autosave();

    void buildActions();
    void buildMenus();
    void buildLayout();
    void wire();
    void applyShortcuts();
    void syncChecks();
    void updateActions();
    void updateTabs();
    void updateTitle();
    void updateMagic();
    void rebuildRecent();
    void rebuildExportMenu();
    void setViewerFullscreen(bool on);
    void showMagic();

    void showTimelineMenu(const TimelineContext& ctx);
    void showTrackMenu(const QPoint& global, const Uuid& track);
    void renameTrack(const Uuid& track);
    void trackGain(const Uuid& track);
    void addTrack(bool video);
    void revealInMedia();
    void deleteCommand(bool ripple);
    QAction* act(const QString& id) const { return actions_.value(id); }
    void on(const QString& id, std::function<void()> fn);
    template <class F>
    void withDoc(F fn) {
        if (EditorDoc* d = doc()) fn(*d);
    }

    QList<EditorDoc*> docs_;
    int current_ = -1;
    QMap<QString, QAction*> actions_;
    TabStrip* tabs_ = nullptr;
    LibraryPanel* library_ = nullptr;
    ViewerPanel* viewer_ = nullptr;
    InspectorPanel* inspector_ = nullptr;
    TimelinePanel* timeline_ = nullptr;
    QSplitter *hsplit_ = nullptr, *vsplit_ = nullptr;
    QToolButton* pill_ = nullptr;
    QMenu* pillMenu_ = nullptr;
    QMenu* recentMenu_ = nullptr;
    QPushButton *magicButton_ = nullptr, *exportButton_ = nullptr;
    MagicPopover* magic_ = nullptr;
    ExportQueue queue_;
    QTimer autosaveTimer_;
    bool viewerFull_ = false;
    int viewerIndex_ = 1;
    int untitledCounter_ = 0;
};

}  // namespace editroom
