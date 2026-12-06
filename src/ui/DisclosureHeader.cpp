#include "ui/DisclosureHeader.h"

#include "ui/Icons.h"
#include "ui/Theme.h"

#include <QEasingCurve>
#include <QGraphicsOpacityEffect>
#include <QLayout>
#include <QParallelAnimationGroup>
#include <QPainter>
#include <QPointer>

namespace editroom {

DisclosureHeader::DisclosureHeader(const QString& title, QWidget* parent) : QAbstractButton(parent) {
    setText(title);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(28);
}

QSize DisclosureHeader::sizeHint() const { return QSize(120, 28); }

void DisclosureHeader::setProgress(qreal p) {
    progress_ = p;
    update();
}

void DisclosureHeader::setOpen(bool open, bool animated) {
    open_ = open;
    if (anim_) anim_->stop();
    if (!animated) {
        setProgress(open ? 1 : 0);
        return;
    }
    if (!anim_) {
        anim_ = new QPropertyAnimation(this, "progress", this);
        anim_->setEasingCurve(QEasingCurve::OutCubic);
    }
    anim_->setDuration(260);
    anim_->setStartValue(progress_);
    anim_->setEndValue(open ? 1.0 : 0.0);
    anim_->start();
}

void DisclosureHeader::paintEvent(QPaintEvent*) {
    const Palette& pal = themePalette();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    QRectF r = rect();
    if (hover_ || isDown()) {
        QColor bg = pal.hover;
        bg.setAlphaF(isDown() ? 0.9 : 0.6);
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawRoundedRect(r.adjusted(-4, 1, 4, -1), 8, 8);
    }
    // Rotating chevron (0 = pointing right, 1 = pointing down).
    const double s = 14;
    QPointF c(s / 2 + 1, r.height() / 2);
    p.save();
    p.translate(c);
    p.rotate(90.0 * progress_);
    QColor col = progress_ > 0.5 ? pal.text : pal.dim;
    Icons::paint(p, Glyph::Chevron, QRectF(-s / 2, -s / 2, s, s), col);
    p.restore();
    QFont f = font();
    f.setWeight(QFont::Bold);
    p.setFont(f);
    p.setPen(pal.text);
    p.drawText(QRectF(s + 8, 0, r.width() - s - 8, r.height()), Qt::AlignVCenter | Qt::AlignLeft, text());
    if (hasFocus()) {
        p.setPen(QPen(systemColors().blue, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(-3, 1, 3, -1), 8, 8);
    }
}

void DisclosureHeader::animateBody(QWidget* body, bool show, bool animated) {
    if (auto* old = body->findChild<QParallelAnimationGroup*>("disclosureAnim")) {
        old->stop();
        old->deleteLater();
    }
    auto finish = [body, show] {
        body->setMaximumHeight(QWIDGETSIZE_MAX);
        body->setGraphicsEffect(nullptr);
        body->setVisible(show);
    };
    if (!animated) {
        finish();
        return;
    }
    int full;
    if (show) {
        body->setMaximumHeight(0);
        body->setVisible(true);
        if (body->layout()) body->layout()->activate();
        full = std::max(body->sizeHint().height(), 1);
    } else {
        full = std::max(body->height(), 1);
    }
    auto* fx = new QGraphicsOpacityEffect(body);
    body->setGraphicsEffect(fx);
    auto* group = new QParallelAnimationGroup(body);
    group->setObjectName("disclosureAnim");
    auto* h = new QPropertyAnimation(body, "maximumHeight");
    h->setDuration(show ? 300 : 240);
    h->setEasingCurve(QEasingCurve::OutCubic);
    h->setStartValue(show ? 0 : full);
    h->setEndValue(show ? full : 0);
    auto* o = new QPropertyAnimation(fx, "opacity");
    o->setDuration(show ? 260 : 160);
    o->setEasingCurve(QEasingCurve::OutCubic);
    o->setStartValue(show ? 0.0 : 1.0);
    o->setEndValue(show ? 1.0 : 0.0);
    group->addAnimation(h);
    group->addAnimation(o);
    QObject::connect(group, &QAbstractAnimation::finished, body, finish);
    group->start(QAbstractAnimation::DeleteWhenStopped);
}

}  // namespace editroom
