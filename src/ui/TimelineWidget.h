#pragma once

#include "ui/EditorDoc.h"

#include <QMap>
#include <QMimeData>
#include <QWidget>

namespace editroom {

struct TimelineContext {
    enum class Where { clip, gap, lane, ruler, header, captions } where = Where::lane;
    QPoint global;
    Uuid clip{};
    Uuid track{};
    double time = 0;
};

class TimelineWidget : public QWidget {
    Q_OBJECT
public:
    enum class Tool { select, blade };
    static constexpr int headerWidth = 172;
    static constexpr int rulerHeight = 28;

    explicit TimelineWidget(QWidget* parent = nullptr);
    void setDoc(EditorDoc* doc);
    void setTool(Tool t);
    Tool tool() const { return tool_; }

    double pps() const { return pps_; }
    int scrollX() const { return scrollX_; }
    int scrollY() const { return scrollY_; }
    int trackHeight() const { return trackH_; }
    int contentWidth() const;
    int contentHeight() const;
    int laneWidth() const { return std::max(1, width() - headerWidth); }
    void setScrollX(int px);
    void setScrollY(int px);
    void setTrackHeight(int h);
    void setPps(double pps, double anchorTime = -1);
    void zoomBy(double factor);
    void zoomFit();
    void followPlayhead();

signals:
    void viewChanged();
    void contextRequested(const TimelineContext& ctx);
    void skimRequested(double time);   // < 0 when the pointer leaves
    void scrubbed(double time);        // playhead dragged
    void clipActivated(const Uuid& clip);
    void renameTrackRequested(const Uuid& track);
    void gainTrackRequested(const Uuid& track);
    void addTrackRequested(bool video);
    void trackMenuRequested(const QPoint& global, const Uuid& track);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void leaveEvent(QEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dragMoveEvent(QDragMoveEvent*) override;
    void dragLeaveEvent(QDragLeaveEvent*) override;
    void dropEvent(QDropEvent*) override;

private:
    struct Row {
        enum Kind { caption, video, audio } kind;
        int index = -1;  // index in the track vector
        const Track* track = nullptr;
        int y = 0, h = 0;
    };
    struct Hit {
        enum Kind { none, ruler, header, clip, lane } kind = none;
        int row = -1;
        Uuid clipId{};
        enum Zone { body, left, right } zone = body;
        double time = 0;
    };
    enum class Drag { none, playhead, move, trimLeft, trimRight, marquee, gain } drag_ = Drag::none;

    std::vector<Row> rows() const;
    double timeAt(double x) const { return (x - headerWidth + scrollX_) / pps_; }
    double xAt(double t) const { return headerWidth + t * pps_ - scrollX_; }
    QRectF clipRect(const Clip& c, const Row& r) const;
    Hit hitTest(const QPointF& p) const;
    double snapped(double t, const std::vector<Uuid>& ignore, bool edges = true) const;
    QString trackLabel(const Row& r) const;
    struct Buttons { QRectF name, eye, lock, mute, solo, db, menu, meter; };
    Buttons buttons(const Row& r) const;
    void paintClip(QPainter& p, const Clip& c, const Row& r, const QRectF& box);
    void updatePlayhead();
    QRectF dirty_;                    // region being repainted: clips, filmstrips and waveforms skip the rest
    int paintedPlayheadX_ = -1000000; // where the playhead was last drawn
    void paintRuler(QPainter& p);
    void paintHeader(QPainter& p, const Row& r);
    void updateCursor(const Hit& h, const QPointF& pos);
    void emitContext(const QPoint& global, const Hit& hit);
    void placeDropped(const QMimeData* mime, double time, int rowIndex);

    EditorDoc* doc_ = nullptr;
    Tool tool_ = Tool::select;
    double pps_ = 80;
    int scrollX_ = 0, scrollY_ = 0, trackH_ = 56;
    QPointF press_;
    double pressTime_ = 0;
    Uuid primary_{};
    std::map<Uuid, double> origStart_, origEnd_;
    std::map<Uuid, double> origSource_;
    double trimOrigEdge_ = 0;
    double gainOrig_ = 0;
    int gainRow_ = -1;
    bool dragMoved_ = false;
    QRectF marquee_;
    mutable double snapGuide_ = -1;
    double hoverTime_ = -1;
    QPointF uiHover_{-1, -1};  // cursor over header/corner buttons (for hover states)
    double dropTime_ = -1;
    int dropRow_ = -1;
};

}  // namespace editroom
