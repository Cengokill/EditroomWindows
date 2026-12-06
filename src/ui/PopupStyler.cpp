#include "ui/PopupStyler.h"

#include "ui/Icons.h"
#include "ui/Theme.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QEasingCurve>
#include <QEvent>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QScreen>
#include <QStyledItemDelegate>
#include <QWidget>

#include <algorithm>

namespace editroom {
namespace {

constexpr int kRadius = 16;       // popup corner radius
constexpr int kBlurReduction = 5;  // blur = shrink then enlarge smoothly
constexpr int kBackdropLimit = 95; // brightest backdrop the dark tint keeps readable

bool isMenu(QObject* o) { return qobject_cast<QMenu*>(o) != nullptr; }
bool isComboList(QObject* o) { return QByteArray(o->metaObject()->className()) == "QComboBoxPrivateContainer"; }

// "Liquid glass" popup surface: the screen area the popup will cover is captured once per opening and blurred
// lightly, then painted under a translucent tint, a soft top highlight and a light rim, clipped to a rounded panel.
class GlassPainter final : public QObject {
public:
    GlassPainter(QWidget* popup, bool ownPaint) : QObject(popup), popup_(popup), ownPaint_(ownPaint) { popup->installEventFilter(this); }

protected:
    bool eventFilter(QObject* watched, QEvent* e) override {
        if (watched != popup_) return false;
        switch (e->type()) {
        case QEvent::Show:
            open();
            break;
        case QEvent::Hide:
            backdrop_ = {};
            break;
        case QEvent::Paint:
            paint();
            return !ownPaint_;  // a combo list's own opaque frame must not cover the glass
        default:
            break;
        }
        return false;
    }

private:
    void open() {
        popup_->setWindowOpacity(0.0);  // invisible while the screen behind it is captured
        widenComboList();
        capture();
        auto* fade = new QPropertyAnimation(popup_, "windowOpacity", popup_);
        fade->setDuration(180);
        fade->setStartValue(0.0);
        fade->setEndValue(1.0);
        fade->setEasingCurve(QEasingCurve::OutCubic);
        fade->start(QAbstractAnimation::DeleteWhenStopped);
    }
    void widenComboList() {
        if (!isComboList(popup_)) return;
        auto* view = popup_->findChild<QAbstractItemView*>();
        if (!view || !view->model()) return;
        int widest = 0;
        for (int i = 0; i < view->model()->rowCount(); ++i)
            widest = std::max(widest, view->fontMetrics().horizontalAdvance(view->model()->index(i, 0).data().toString()));
        int need = widest + 26 + 22 + 2 * 8 + 12;
        if (need > popup_->width()) popup_->resize(need, popup_->height());
    }
    void capture() {
        backdrop_ = {};
        veil_ = 0;
        const QRect area = popup_->geometry();
        QScreen* screen = QGuiApplication::screenAt(area.center());
        if (!screen) screen = popup_->screen();
        if (!screen || area.isEmpty()) return;
        const QRect local = area.translated(-screen->geometry().topLeft());
        const QImage behind = screen->grabWindow(0, local.x(), local.y(), local.width(), local.height()).toImage();
        if (behind.isNull()) return;
        const QSize reduced = (behind.size() / kBlurReduction).expandedTo(QSize(1, 1));
        backdrop_ = QPixmap::fromImage(behind.scaled(reduced, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                                           .scaled(behind.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        if (!themeIsLight()) {
            const QImage areas = behind.scaled(8, 8, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            int brightest = 0;
            for (int y = 0; y < areas.height(); ++y)
                for (int x = 0; x < areas.width(); ++x) brightest = std::max(brightest, qGray(areas.pixel(x, y)));
            if (brightest > kBackdropLimit) veil_ = qreal(brightest - kBackdropLimit) / std::max(1, brightest - 28);
        }
    }
    void paint() {
        QPainter p(popup_);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QRectF panel = QRectF(popup_->rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath shape;
        shape.addRoundedRect(panel, kRadius - 0.5, kRadius - 0.5);
        const bool light = themeIsLight();
        p.save();
        p.setClipPath(shape);
        if (!backdrop_.isNull()) {
            p.drawPixmap(popup_->rect(), backdrop_);
            if (veil_ > 0) p.fillPath(shape, QColor(28, 28, 30, int(255 * std::min<qreal>(veil_, 1))));
        }
        QLinearGradient tint(panel.topLeft(), panel.bottomLeft());
        if (light) {
            tint.setColorAt(0, QColor(255, 255, 255, 205));
            tint.setColorAt(1, QColor(246, 246, 248, 185));
        } else {
            tint.setColorAt(0, QColor(90, 90, 92, 125));
            tint.setColorAt(0.25, QColor(44, 44, 46, 110));
            tint.setColorAt(1, QColor(30, 30, 32, 130));
        }
        p.fillPath(shape, tint);
        p.restore();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(light ? QColor(0, 0, 0, 38) : QColor(255, 255, 255, 48), 1));
        p.drawPath(shape);
    }
    QWidget* popup_;
    bool ownPaint_;
    QPixmap backdrop_;
    qreal veil_ = 0;
};

// Combo list rows: a full blue capsule under the pointer, and a check mark on the current choice.
class GlassItemDelegate final : public QStyledItemDelegate {
public:
    GlassItemDelegate(QComboBox* owner, QObject* parent) : QStyledItemDelegate(parent), owner_(owner) {}
    QSize sizeHint(const QStyleOptionViewItem& o, const QModelIndex& i) const override {
        QSize s = QStyledItemDelegate::sizeHint(o, i);
        s.setHeight(std::max(s.height(), 30));
        return s;
    }
    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QStyleOptionViewItem item = option;
        const bool enabled = index.flags().testFlag(Qt::ItemIsEnabled);
        const bool hot = enabled && (item.state & (QStyle::State_Selected | QStyle::State_MouseOver));
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (hot) {
            const QRectF pill = QRectF(item.rect).adjusted(0, 1, 0, -1);
            p->setPen(Qt::NoPen);
            p->setBrush(systemColors().blue);
            p->drawRoundedRect(pill, pill.height() / 2, pill.height() / 2);
        }
        if (enabled && owner_ && index.row() == owner_->currentIndex()) {
            p->setPen(QPen(hot ? QColor(Qt::white) : themePalette().text, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const int x = item.rect.left() + 12, y = item.rect.center().y();
            p->drawLine(QPoint(x, y), QPoint(x + 3, y + 3));
            p->drawLine(QPoint(x + 3, y + 3), QPoint(x + 8, y - 4));
        }
        p->restore();
        item.rect.adjust(34, 0, -8, 0);
        item.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver);
        item.palette.setColor(QPalette::Text, hot ? QColor(Qt::white) : (enabled ? themePalette().text : themePalette().dim));
        QStyledItemDelegate::paint(p, item, index);
    }

private:
    QComboBox* owner_;
};

}  // namespace

PopupStyler::PopupStyler(QObject* parent) : QObject(parent) {
    // Qt rolls/fades popups in from an opaque snapshot, which would replace the glass: the glass fades itself in.
    QApplication::setEffectEnabled(Qt::UI_AnimateMenu, false);
    QApplication::setEffectEnabled(Qt::UI_FadeMenu, false);
    QApplication::setEffectEnabled(Qt::UI_AnimateCombo, false);
}

bool PopupStyler::eventFilter(QObject* o, QEvent* e) {
    if (e->type() != QEvent::Polish || !o->isWidgetType()) return false;
    auto* w = static_cast<QWidget*>(o);
    if (auto* combo = qobject_cast<QComboBox*>(w)) {
        if (!combo->property("glassItems").toBool()) {
            combo->setProperty("glassItems", true);
            combo->view()->setItemDelegate(new GlassItemDelegate(combo, combo->view()));
            combo->view()->viewport()->setAutoFillBackground(false);
        }
        return false;
    }
    if ((isMenu(w) || isComboList(w)) && !w->property("glassPopup").toBool() && w->isWindow()) {
        w->setProperty("glassPopup", true);
        w->setWindowFlag(Qt::FramelessWindowHint, true);
        w->setWindowFlag(Qt::NoDropShadowWindowHint, true);
        w->setAttribute(Qt::WA_TranslucentBackground, true);
        if (isComboList(w))
            if (auto* view = w->findChild<QAbstractItemView*>()) view->viewport()->setAutoFillBackground(false);
        new GlassPainter(w, isMenu(w));
    }
    return false;
}

}  // namespace editroom
