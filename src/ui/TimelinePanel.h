#pragma once

#include "ui/EditorDoc.h"
#include "ui/TimelineWidget.h"

#include <QMap>
#include <QWidget>

class QAction;
class QLabel;
class QPushButton;
class QScrollBar;
class QSlider;
class QToolButton;

namespace editroom {

// Timeline toolbar (44 pt), the timeline itself, its scrollbars, the zoom slider and the track-height bar.
class TimelinePanel : public QWidget {
    Q_OBJECT
public:
    explicit TimelinePanel(const QMap<QString, QAction*>& actions, QWidget* parent = nullptr);
    void setDoc(EditorDoc* doc);
    TimelineWidget* view() const { return view_; }

private:
    void syncBars();
    void syncRange();
    QToolButton* button(const QString& id, const QString& text = {});

    QMap<QString, QAction*> actions_;
    TimelineWidget* view_ = nullptr;
    QScrollBar* hbar_ = nullptr;
    QScrollBar* vbar_ = nullptr;
    QSlider* zoom_ = nullptr;
    QSlider* height_ = nullptr;
    QWidget* range_ = nullptr;
    QPushButton *inButton_ = nullptr, *outButton_ = nullptr, *clearButton_ = nullptr;
    QLabel* durLabel_ = nullptr;
    EditorDoc* doc_ = nullptr;
    bool syncing_ = false;
};

}  // namespace editroom
