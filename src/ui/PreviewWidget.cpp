#include "ui/PreviewWidget.h"

#include "ui/Theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace editroom {

PreviewWidget::PreviewWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(320, 180);
    setMouseTracking(true);
}

void PreviewWidget::setImage(const QImage& image) {
    image_ = image;
    update();
}

void PreviewWidget::setSequence(int w, int h) {
    if (w == seqW_ && h == seqH_) return;
    seqW_ = std::max(1, w);
    seqH_ = std::max(1, h);
    update();
}

void PreviewWidget::setZoom(double zoom) {
    zoom_ = zoom;
    update();
}

void PreviewWidget::setSkimLabel(const QString& name, const QString& timecode) {
    skimName_ = name;
    skimTime_ = timecode;
    update();
}

void PreviewWidget::clearSkimLabel() {
    if (skimName_.isEmpty() && skimTime_.isEmpty()) return;
    skimName_.clear();
    skimTime_.clear();
    update();
}

void PreviewWidget::setManipulable(int kind, double x, double y, double scale) {
    manipKind_ = kind;
    posX_ = x;
    posY_ = y;
    posScale_ = scale;
}

void PreviewWidget::setMask(const std::optional<ClipMask>& mask) {
    mask_ = mask;
    update();
}

QRectF PreviewWidget::frameRect() const {
    QSizeF size(seqW_, seqH_);
    if (zoom_ <= 0) size.scale(width() - 16, height() - 16, Qt::KeepAspectRatio);
    else size *= zoom_;
    return QRectF((width() - size.width()) / 2, (height() - size.height()) / 2, size.width(), size.height());
}

QPointF PreviewWidget::toFrame(const QPointF& p) const {
    QRectF r = frameRect();
    return QPointF((p.x() - r.left()) / r.width(), (p.y() - r.top()) / r.height());
}

void PreviewWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor(0, 0, 0));
    QRectF r = frameRect();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setClipRect(rect());
    if (!image_.isNull()) p.drawImage(r, image_);
    else p.fillRect(r, QColor(0x07, 0x07, 0x07));
    p.setPen(QPen(QColor(255, 255, 255, 30), 1));
    p.drawRect(r.adjusted(0, 0, -1, -1));
    if (empty_ && image_.isNull()) {
        p.setPen(QColor(0x8A, 0x8A, 0x86));
        p.setFont(QFont(font().family(), 12));
        p.drawText(r, Qt::AlignCenter, "Import media to start\nDrop video, photos or audio here");
    }
    if (manipKind_ > 0 && dragging_) {
        // Centre guides while dragging
        p.setPen(QPen(QColor(255, 212, 59, 160), 1, Qt::DashLine));
        if (std::abs(posX_) < 0.001 || std::abs(posX_ - 0.5) < 0.001) p.drawLine(QPointF(r.center().x(), r.top()), QPointF(r.center().x(), r.bottom()));
        if (std::abs(posY_) < 0.001 || std::abs(posY_ - 0.5) < 0.001) p.drawLine(QPointF(r.left(), r.center().y()), QPointF(r.right(), r.center().y()));
    }
    if (mask_ && mask_->on) {
        p.save();
        p.translate(r.left() + mask_->x * r.width(), r.top() + mask_->y * r.height());
        p.rotate(mask_->rotation);
        QRectF box(-mask_->width * r.width() / 2, -mask_->height * r.height() / 2, mask_->width * r.width(), mask_->height * r.height());
        p.setPen(QPen(QColor("#FFD43B"), 1.5));
        p.setBrush(Qt::NoBrush);
        double radius = std::min(box.width(), box.height()) / 2 * clampd(mask_->corners / 100, 0, 1);
        p.drawRoundedRect(box, radius, radius);
        p.setBrush(QColor("#FFD43B"));
        p.setPen(QPen(Qt::black, 1));
        for (QPointF c : {box.topLeft(), QPointF(box.center().x(), box.top()), box.topRight(), QPointF(box.right(), box.center().y()), box.bottomRight(),
                          QPointF(box.center().x(), box.bottom()), box.bottomLeft(), QPointF(box.left(), box.center().y())})
            p.drawRect(QRectF(c.x() - 4, c.y() - 4, 8, 8));
        p.restore();
    }
    if (!skimName_.isEmpty() || !skimTime_.isEmpty()) {
        QString text = skimName_.isEmpty() ? skimTime_ : skimName_ + "   " + skimTime_;
        p.setFont(QFont(font().family(), 9, QFont::DemiBold));
        QFontMetrics fm(p.font());
        QRectF label(r.left() + 10, r.top() + 10, fm.horizontalAdvance(text) + 16, 22);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 170));
        p.drawRoundedRect(label, 5, 5);
        p.setPen(Qt::white);
        p.drawText(label, Qt::AlignCenter, text);
    }
}

PreviewWidget::Handle PreviewWidget::maskHandleAt(const QPointF& pos) const {
    if (!mask_ || !mask_->on) return Handle::none;
    QRectF r = frameRect();
    QTransform t;
    t.translate(r.left() + mask_->x * r.width(), r.top() + mask_->y * r.height());
    t.rotate(mask_->rotation);
    QPointF local = t.inverted().map(pos);
    double hw = mask_->width * r.width() / 2, hh = mask_->height * r.height() / 2;
    auto near = [&](double x, double y) { return std::abs(local.x() - x) < 9 && std::abs(local.y() - y) < 9; };
    if (near(-hw, -hh)) return Handle::tl;
    if (near(0, -hh)) return Handle::t;
    if (near(hw, -hh)) return Handle::tr;
    if (near(hw, 0)) return Handle::r;
    if (near(hw, hh)) return Handle::br;
    if (near(0, hh)) return Handle::b;
    if (near(-hw, hh)) return Handle::bl;
    if (near(-hw, 0)) return Handle::l;
    if (std::abs(local.x()) <= hw && std::abs(local.y()) <= hh) return Handle::body;
    return Handle::none;
}

void PreviewWidget::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    pressFrame_ = toFrame(e->position());
    Handle h = maskHandleAt(e->position());
    if (h != Handle::none) {
        maskDrag_ = h;
        startMask_ = *mask_;
        emit maskBegan();
        return;
    }
    if (manipKind_ > 0 && frameRect().contains(e->position())) {
        dragging_ = true;
        startX_ = posX_;
        startY_ = posY_;
        emit moveBegan();
    }
}

void PreviewWidget::mouseMoveEvent(QMouseEvent* e) {
    QPointF f = toFrame(e->position());
    if (maskDrag_ != Handle::none) {
        ClipMask m = startMask_;
        QPointF d = f - pressFrame_;
        QRectF r = frameRect();
        if (maskDrag_ == Handle::body) {
            m.x = clampd(startMask_.x + d.x(), 0, 1);
            m.y = clampd(startMask_.y + d.y(), 0, 1);
            if (std::abs(m.x - 0.5) < 0.012) m.x = 0.5;
            if (std::abs(m.y - 0.5) < 0.012) m.y = 0.5;
        } else {
            // Edge handles resize around the opposite edge; corners keep the shape square when Shift is held.
            double l = startMask_.x - startMask_.width / 2, rr = startMask_.x + startMask_.width / 2;
            double t = startMask_.y - startMask_.height / 2, b = startMask_.y + startMask_.height / 2;
            bool left = maskDrag_ == Handle::tl || maskDrag_ == Handle::l || maskDrag_ == Handle::bl;
            bool right = maskDrag_ == Handle::tr || maskDrag_ == Handle::r || maskDrag_ == Handle::br;
            bool top = maskDrag_ == Handle::tl || maskDrag_ == Handle::t || maskDrag_ == Handle::tr;
            bool bottom = maskDrag_ == Handle::bl || maskDrag_ == Handle::b || maskDrag_ == Handle::br;
            if (left) l = std::min(rr - 0.02, l + d.x());
            if (right) rr = std::max(l + 0.02, rr + d.x());
            if (top) t = std::min(b - 0.02, t + d.y());
            if (bottom) b = std::max(t + 0.02, b + d.y());
            if (e->modifiers() & Qt::ShiftModifier) {
                // Align on a square in pixels.
                double wpx = (rr - l) * r.width(), hpx = (b - t) * r.height(), side = std::min(wpx, hpx);
                if (left) l = rr - side / r.width(); else rr = l + side / r.width();
                if (top) t = b - side / r.height(); else b = t + side / r.height();
            }
            m.x = (l + rr) / 2;
            m.y = (t + b) / 2;
            m.width = rr - l;
            m.height = b - t;
        }
        emit maskChanged(m);
        return;
    }
    if (dragging_) {
        double nx = startX_ + (f.x() - pressFrame_.x());
        double ny = startY_ + (f.y() - pressFrame_.y());
        double cx = manipKind_ == 1 ? 0.5 : 0.0;  // text is positioned from 0..1, transforms from the centre
        if (std::abs(nx - cx) < 0.012) nx = cx;
        if (std::abs(ny - cx) < 0.012) ny = cx;
        posX_ = nx;
        posY_ = ny;
        emit moved(nx, ny);
        update();
        return;
    }
    Handle h = maskHandleAt(e->position());
    if (h == Handle::none) setCursor(manipKind_ > 0 ? Qt::SizeAllCursor : Qt::ArrowCursor);
    else if (h == Handle::body) setCursor(Qt::SizeAllCursor);
    else if (h == Handle::t || h == Handle::b) setCursor(Qt::SizeVerCursor);
    else if (h == Handle::l || h == Handle::r) setCursor(Qt::SizeHorCursor);
    else if (h == Handle::tl || h == Handle::br) setCursor(Qt::SizeFDiagCursor);
    else setCursor(Qt::SizeBDiagCursor);
}

void PreviewWidget::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    if (maskDrag_ != Handle::none) {
        maskDrag_ = Handle::none;
        emit maskEnded();
    }
    if (dragging_) {
        dragging_ = false;
        emit manipulationEnded();
        update();
    }
}

void PreviewWidget::wheelEvent(QWheelEvent* e) {
    if (manipKind_ == 2 && (e->modifiers() & Qt::ControlModifier)) {
        emit moveBegan();
        emit scaled(std::pow(1.0012, e->angleDelta().y()));
        emit manipulationEnded();
        e->accept();
    }
}

}  // namespace editroom
