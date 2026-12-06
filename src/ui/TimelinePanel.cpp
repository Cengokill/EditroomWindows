#include "ui/TimelinePanel.h"

#include "ui/AppSettings.h"
#include "ui/Icons.h"
#include "ui/Theme.h"

#include <QAction>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollBar>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

namespace editroom {

QToolButton* TimelinePanel::button(const QString& id, const QString& text) {
    static const QMap<QString, Glyph> glyphs = {
        {"tool.select", Glyph::Select}, {"tool.blade", Glyph::Blade},     {"clip.split", Glyph::Split},
        {"edit.delete", Glyph::Trash},  {"view.strip", Glyph::Filmstrip}, {"view.snap", Glyph::Snap},
        {"view.sticky", Glyph::Sticky}, {"view.skim", Glyph::Skim},       {"view.audio", Glyph::AudioScrub},
        {"view.zoomFit", Glyph::ZoomFit}};
    auto* b = new QToolButton;
    if (QAction* a = actions_.value(id)) {
        if (glyphs.contains(id)) {
            // Icon lives on the action so checkable-state updates keep it; hidden in menus.
            a->setIcon(Icons::icon(glyphs.value(id), id == "edit.delete" ? systemColors().red : QColor()));
            a->setIconVisibleInMenu(false);
        }
        b->setDefaultAction(a);
        if (!text.isEmpty()) b->setText(text);
    }
    b->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    b->setIconSize(QSize(16, 16));
    b->setAutoRaise(false);
    b->setFixedHeight(30);
    if (text.isEmpty()) b->setFixedWidth(34);
    return b;
}

TimelinePanel::TimelinePanel(const QMap<QString, QAction*>& actions, QWidget* parent) : QWidget(parent), actions_(actions) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* bar = new QWidget;
    bar->setFixedHeight(44);
    bar->setObjectName("timelineBar");
    auto* row = new QHBoxLayout(bar);
    row->setContentsMargins(10, 0, 10, 0);
    row->setSpacing(6);
    row->addWidget(button("tool.select", "Select"));
    row->addWidget(button("tool.blade", "Cut"));
    auto sep = [&] {
        auto* f = new QFrame;
        f->setFrameShape(QFrame::VLine);
        f->setStyleSheet(QString("color:%1;").arg(themePalette().border.name()));
        row->addSpacing(4);
        row->addWidget(f);
        row->addSpacing(4);
    };
    sep();
    row->addWidget(button("clip.split", "Split"));
    row->addWidget(button("edit.delete", "Delete"));
    // In/Out cartouche
    range_ = new QWidget;
    auto* rl = new QHBoxLayout(range_);
    rl->setContentsMargins(8, 0, 0, 0);
    rl->setSpacing(4);
    inButton_ = new QPushButton;
    outButton_ = new QPushButton;
    durLabel_ = new QLabel;
    clearButton_ = new QPushButton;
    clearButton_->setIcon(Icons::icon(Glyph::Close));
    clearButton_->setIconSize(QSize(12, 12));
    clearButton_->setToolTip("Clear In/Out (Shift+X)");
    clearButton_->setFixedWidth(30);
    for (auto* b : {inButton_, outButton_}) b->setFixedHeight(30);
    clearButton_->setFixedHeight(30);
    rl->addWidget(inButton_);
    rl->addWidget(outButton_);
    rl->addWidget(durLabel_);
    rl->addWidget(clearButton_);
    row->addWidget(range_);
    range_->hide();
    row->addStretch();
    for (const char* id : {"view.strip", "view.snap", "view.sticky", "view.skim", "view.audio"}) row->addWidget(button(id));
    row->addWidget(button("view.zoomFit", "Zoom to Fit"));
    root->addWidget(bar);

    view_ = new TimelineWidget;
    hbar_ = new QScrollBar(Qt::Horizontal);
    vbar_ = new QScrollBar(Qt::Vertical);
    zoom_ = new QSlider(Qt::Horizontal);
    zoom_->setRange(0, 1000);
    zoom_->setFixedWidth(120);
    zoom_->setToolTip("Zoom");
    height_ = new QSlider(Qt::Vertical);
    height_->setRange(30, 140);
    height_->setValue(view_->trackHeight());
    height_->setFixedWidth(14);
    height_->setToolTip("Track height");

    auto* grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(0);
    grid->addWidget(view_, 0, 0);
    grid->addWidget(vbar_, 0, 1);
    grid->addWidget(height_, 0, 2);
    root->addLayout(grid, 1);
    auto* bl = new QHBoxLayout;
    bl->setContentsMargins(TimelineWidget::headerWidth, 0, 0, 0);
    bl->setSpacing(6);
    bl->addWidget(hbar_, 1);
    bl->addWidget(zoom_);
    root->addLayout(bl);

    connect(view_, &TimelineWidget::viewChanged, this, [this] {
        syncBars();
        syncRange();
    });
    connect(hbar_, &QScrollBar::valueChanged, this, [this](int v) {
        if (!syncing_) view_->setScrollX(v);
    });
    connect(vbar_, &QScrollBar::valueChanged, this, [this](int v) {
        if (!syncing_) view_->setScrollY(v);
    });
    connect(height_, &QSlider::valueChanged, this, [this](int v) { view_->setTrackHeight(v); });
    connect(zoom_, &QSlider::valueChanged, this, [this](int v) {
        if (syncing_) return;
        view_->setPps(2.0 * std::pow(1000.0, v / 1000.0), doc_ ? doc_->time() : 0);
    });
    connect(inButton_, &QPushButton::clicked, this, [this] {
        if (doc_ && doc_->project().inPoint) doc_->seek(*doc_->project().inPoint);
    });
    connect(outButton_, &QPushButton::clicked, this, [this] {
        if (doc_ && doc_->project().outPoint) doc_->seek(*doc_->project().outPoint);
    });
    connect(clearButton_, &QPushButton::clicked, this, [this] {
        if (QAction* a = actions_.value("mark.clear")) a->trigger();
    });
    connect(&AppSettings::instance(), &AppSettings::changed, this, [this] { syncRange(); });
}

void TimelinePanel::setDoc(EditorDoc* doc) {
    if (doc_) doc_->disconnect(this);
    doc_ = doc;
    view_->setDoc(doc);
    if (doc_) {
        connect(doc_, &EditorDoc::changed, this, &TimelinePanel::syncRange);
        connect(doc_, &EditorDoc::timeChanged, this, [this](double) { syncRange(); });
    }
    syncBars();
    syncRange();
}

void TimelinePanel::syncBars() {
    syncing_ = true;
    int maxX = std::max(0, view_->contentWidth() - view_->laneWidth());
    hbar_->setRange(0, maxX);
    hbar_->setPageStep(view_->laneWidth());
    hbar_->setValue(view_->scrollX());
    int viewH = std::max(1, view_->height() - TimelineWidget::rulerHeight);
    int maxY = std::max(0, view_->contentHeight() - viewH);
    vbar_->setRange(0, maxY);
    vbar_->setPageStep(viewH);
    vbar_->setValue(view_->scrollY());
    vbar_->setVisible(maxY > 0);
    zoom_->setValue((int)std::lround(1000.0 * std::log(view_->pps() / 2.0) / std::log(1000.0)));
    syncing_ = false;
}

void TimelinePanel::syncRange() {
    if (!doc_) return;
    const Project& p = doc_->project();
    bool smpte = AppSettings::instance().smpteTimecode;
    bool any = p.inPoint || p.outPoint;
    range_->setVisible(any);
    if (!any) return;
    inButton_->setText("In " + (p.inPoint ? formatTimecode(*p.inPoint, p.fps, smpte) : QString("—")));
    outButton_->setText("Out " + (p.outPoint ? formatTimecode(*p.outPoint, p.fps, smpte) : QString("—")));
    double a = p.inPoint.value_or(0), b = p.outPoint.value_or(p.duration());
    durLabel_->setText("Dur " + formatTimecode(std::max(0.0, b - a), p.fps, smpte));
}

}  // namespace editroom
