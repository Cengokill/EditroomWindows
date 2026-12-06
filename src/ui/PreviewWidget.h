#pragma once

#include "core/Project.h"

#include <QImage>
#include <QWidget>

namespace editroom {

// The picture area of the viewer: letterboxed frame in the sequence aspect, skim overlay,
// direct manipulation of the selected clip and the mask outline with its handles.
class PreviewWidget : public QWidget {
    Q_OBJECT
public:
    explicit PreviewWidget(QWidget* parent = nullptr);
    void setImage(const QImage& image);
    void setSequence(int width, int height);
    void setZoom(double zoom);  // 0 = fit, otherwise a factor of the sequence size
    void setEmpty(bool empty) { empty_ = empty; update(); }
    void setSkimLabel(const QString& name, const QString& timecode);
    void clearSkimLabel();
    // What the pointer can grab. kind: 0 none, 1 text, 2 visual (position and zoom).
    void setManipulable(int kind, double x, double y, double scale);
    void setMask(const std::optional<ClipMask>& mask);
    QRectF frameRect() const;

signals:
    void moveBegan();
    void moved(double x, double y);            // absolute new position (fractions or transform offsets)
    void scaled(double factor);
    void manipulationEnded();
    void maskBegan();
    void maskChanged(const ClipMask& mask);
    void maskEnded();

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    enum class Handle { none, body, tl, t, tr, r, br, b, bl, l };
    Handle maskHandleAt(const QPointF& p) const;
    QPointF toFrame(const QPointF& p) const;  // 0..1 inside the frame
    QImage image_;
    int seqW_ = 1920, seqH_ = 1080;
    double zoom_ = 0;
    bool empty_ = true;
    QString skimName_, skimTime_;
    int manipKind_ = 0;
    double posX_ = 0, posY_ = 0, posScale_ = 1;
    std::optional<ClipMask> mask_;
    bool dragging_ = false;
    Handle maskDrag_ = Handle::none;
    QPointF pressFrame_;
    double startX_ = 0, startY_ = 0;
    ClipMask startMask_;
};

}  // namespace editroom
