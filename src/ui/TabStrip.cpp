#include "ui/TabStrip.h"

#include "ui/Theme.h"

#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>

namespace editroom {

TabStrip::TabStrip(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setFixedHeight(34);
    setMinimumWidth(200);
}

void TabStrip::setTabs(const QStringList& names, const QList<bool>& dirty, int current) {
    names_ = names;
    dirty_ = dirty;
    current_ = current;
    layoutSlots();
    update();
}

void TabStrip::resizeEvent(QResizeEvent*) { layoutSlots(); }

void TabStrip::layoutSlots() {
    slots_.clear();
    hiddenIndexes_.clear();
    const double plusW = 30, gap = 4, minW = 90, maxW = 190;
    double room = width() - plusW - 6;
    int n = names_.size();
    if (n == 0) {
        plus_ = QRectF(4, 4, plusW - 4, height() - 8);
        more_ = {};
        return;
    }
    // Fit as many tabs as possible at least minW wide; the rest go into the "N more tabs" button.
    int fit = std::max(1, (int)std::floor((room + gap) / (minW + gap)));
    int visible = n;
    double moreW = 0;
    if (n > fit) {
        moreW = 104;
        visible = std::max(1, (int)std::floor((room - moreW + gap) / (minW + gap)));
    }
    // Keep the current tab visible.
    std::vector<int> shown;
    for (int i = 0; i < visible; ++i) shown.push_back(i);
    if (current_ >= visible && visible > 0) shown.back() = current_;
    for (int i = 0; i < n; ++i)
        if (std::find(shown.begin(), shown.end(), i) == shown.end()) hiddenIndexes_ << i;
    double each = std::min(maxW, (room - moreW - gap * (visible - 1)) / std::max(1, visible));
    double x = 4;
    for (int i : shown) {
        Slot s;
        s.index = i;
        s.rect = QRectF(x, 4, each, height() - 8);
        s.close = QRectF(s.rect.right() - 22, s.rect.top() + 5, 16, s.rect.height() - 10);
        slots_.push_back(s);
        x += each + gap;
    }
    if (!hiddenIndexes_.isEmpty()) {
        more_ = QRectF(x, 4, moreW - gap, height() - 8);
        x += moreW;
    } else more_ = {};
    plus_ = QRectF(x, 4, plusW - 4, height() - 8);
}

int TabStrip::indexAt(const QPointF& p) const {
    for (const Slot& s : slots_)
        if (s.rect.contains(p)) return s.index;
    return -1;
}

void TabStrip::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Palette& pal = themePalette();
    p.fillRect(rect(), pal.panel);
    p.setFont(QFont(font().family(), 9));
    for (const Slot& s : slots_) {
        bool cur = s.index == current_;
        bool hov = s.index == hover_;
        p.setPen(cur ? QPen(pal.border) : Qt::NoPen);
        p.setBrush(cur ? pal.field : hov ? pal.hover : Qt::transparent);
        p.drawRoundedRect(s.rect, 6, 6);
        QRectF textRect = s.rect.adjusted(10, 0, -26, 0);
        if (dirty_.value(s.index)) {
            p.setPen(Qt::NoPen);
            p.setBrush(pal.accent);
            p.drawEllipse(QPointF(s.rect.left() + 10, s.rect.center().y()), 3.2, 3.2);
            textRect.adjust(10, 0, 0, 0);
        }
        p.setPen(cur ? pal.text : pal.dim);
        p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(p.font()).elidedText(names_.value(s.index), Qt::ElideRight, (int)textRect.width()));
        if (hov || cur) {
            p.setPen(QPen(hoverClose_ && hov ? pal.text : pal.dim, 1.4));
            QPointF c = s.close.center();
            p.drawLine(c + QPointF(-3.5, -3.5), c + QPointF(3.5, 3.5));
            p.drawLine(c + QPointF(-3.5, 3.5), c + QPointF(3.5, -3.5));
        }
    }
    if (!hiddenIndexes_.isEmpty()) {
        p.setPen(pal.border);
        p.setBrush(pal.field);
        p.drawRoundedRect(more_, 6, 6);
        p.setPen(pal.text);
        p.drawText(more_, Qt::AlignCenter, QString("%1 more tab%2").arg(hiddenIndexes_.size()).arg(hiddenIndexes_.size() == 1 ? "" : "s"));
    }
    p.setPen(pal.text);
    p.setFont(QFont(font().family(), 13));
    p.drawText(plus_, Qt::AlignCenter, "+");
}

void TabStrip::mousePressEvent(QMouseEvent* e) {
    QPointF pos = e->position();
    if (e->button() == Qt::MiddleButton) {
        int i = indexAt(pos);
        if (i >= 0) emit closeRequested(i);
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    if (plus_.contains(pos)) {
        emit newRequested();
        return;
    }
    if (!hiddenIndexes_.isEmpty() && more_.contains(pos)) {
        QMenu menu(this);
        for (int i : hiddenIndexes_) menu.addAction((dirty_.value(i) ? "● " : "") + names_.value(i), this, [this, i] { emit currentChanged(i); });
        menu.exec(mapToGlobal(QPoint((int)more_.left(), height())));
        return;
    }
    for (const Slot& s : slots_)
        if (s.rect.contains(pos)) {
            if (s.close.contains(pos) && (s.index == hover_ || s.index == current_)) emit closeRequested(s.index);
            else emit currentChanged(s.index);
            return;
        }
}

void TabStrip::mouseMoveEvent(QMouseEvent* e) {
    int i = indexAt(e->position());
    bool onClose = false;
    for (const Slot& s : slots_)
        if (s.index == i) onClose = s.close.contains(e->position());
    if (i != hover_ || onClose != hoverClose_) {
        hover_ = i;
        hoverClose_ = onClose;
        update();
    }
}

void TabStrip::leaveEvent(QEvent*) {
    hover_ = -1;
    update();
}

void TabStrip::contextMenuEvent(QContextMenuEvent* e) {
    int i = indexAt(e->pos());
    if (i < 0) return;
    QMenu menu(this);
    menu.addAction("Close Tab", this, [this, i] { emit closeRequested(i); });
    QAction* others = menu.addAction("Close Other Tabs", this, [this, i] { emit closeOthersRequested(i); });
    others->setEnabled(names_.size() > 1);
    menu.exec(e->globalPos());
}

}  // namespace editroom
