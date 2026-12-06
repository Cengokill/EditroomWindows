#pragma once

#include "ui/EditorDoc.h"
#include "ui/PreviewWidget.h"

#include <QElapsedTimer>
#include <QMap>
#include <QTimer>
#include <QWidget>

#include <memory>

class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QToolButton;

namespace editroom {

class LevelMeter;
class RenderWorker;
class SeekBar;

// Viewer: picture, transport bar (76 pt), timecode, meters, zoom and full screen.
class ViewerPanel : public QWidget {
    Q_OBJECT
public:
    explicit ViewerPanel(const QMap<QString, QAction*>& actions, QWidget* parent = nullptr);
    void setDoc(EditorDoc* doc);
    bool playing() const { return playing_; }
    bool loop() const { return loop_; }
    void play();
    void pause();
    void togglePlay();
    void setLoop(bool on);
    void stepFrame(int frames);
    void goToStart();
    void goToEnd();
    void goPreviousEdit();
    void goNextEdit();
    void showSkim(const MediaAsset& asset, double fraction);   // library skimming
    void clearSkim();
    void skimTimeline(double t);                              // timeline skimming; < 0 clears
    void refresh();
    void setFullscreenMode(bool on);
    bool isFullscreenMode() const { return fullscreen_; }
    void setScrubAudio(bool on) { scrubAudio_ = on; }
    void scrubTo(double t);

signals:
    void playingChanged(bool playing);
    void fullscreenExitRequested();
    void openMaskEdit();

protected:
    void keyPressEvent(QKeyEvent*) override;

private:
    void tick();
    void onDocChanged();
    void updateTimecode();
    void updateManipulation();
    void renderNow();
    QMap<QString, QAction*> actions_;
    EditorDoc* doc_ = nullptr;
    PreviewWidget* picture_ = nullptr;
    SeekBar* seek_ = nullptr;
    QLineEdit* timecode_ = nullptr;
    QLabel* duration_ = nullptr;
    QToolButton* playButton_ = nullptr;
    QToolButton* loopButton_ = nullptr;
    QToolButton* fullscreenButton_ = nullptr;
    QComboBox* zoom_ = nullptr;
    LevelMeter* meter_ = nullptr;
    QWidget* bar_ = nullptr;
    QTimer ticker_, renderTimer_, meterTimer_, refineTimer_;
    QElapsedTimer clock_;
    // Pictures are rendered on a worker thread from an immutable copy of the project.
    RenderWorker* worker_ = nullptr;
    std::shared_ptr<const Project> snapshot_;
    bool snapshotDirty_ = true, forceExact_ = false;
    quint64 shownId_ = 0;
    long long lastFrameIndex_ = -1;
    bool playing_ = false, loop_ = false, fullscreen_ = false, scrubAudio_ = true;
    double skimTime_ = -1;
    std::optional<Uuid> skimAsset_;
    bool manipulating_ = false;
    int lastScrubMs_ = 0;
};

}  // namespace editroom
