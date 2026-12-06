#include "ui/Icons.h"

#include "ui/Theme.h"

#include <QIconEngine>
#include <QPainterPath>
#include <QPixmap>

namespace editroom {

bool themeIsLight() { return themePalette().window.lightness() > 128; }

const SystemColors& systemColors() {
    static SystemColors dark{QColor("#0A84FF"), QColor("#30D158"), QColor("#FF453A"), QColor("#FF9F0A"),
                             QColor("#FFD60A"), QColor("#BF5AF2"), QColor("#8E8E93"), QColor("#5E5CE6")};
    static SystemColors light{QColor("#007AFF"), QColor("#34C759"), QColor("#FF3B30"), QColor("#FF9500"),
                              QColor("#FFCC00"), QColor("#AF52DE"), QColor("#8E8E93"), QColor("#5856D6")};
    return themeIsLight() ? light : dark;
}

namespace Icons {
namespace {

constexpr double kStroke = 1.75;

void drawGlyph(QPainter& p, Glyph g, const QColor& c) {
    QPen line(c, kStroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    QPen fillPen(c, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);  // rounds filled corners
    auto stroke = [&] {
        p.setPen(line);
        p.setBrush(Qt::NoBrush);
    };
    auto fill = [&] {
        p.setPen(fillPen);
        p.setBrush(c);
    };
    auto tri = [&](double x1, double y1, double x2, double y2, double x3, double y3) {
        QPainterPath t;
        t.moveTo(x1, y1);
        t.lineTo(x2, y2);
        t.lineTo(x3, y3);
        t.closeSubpath();
        p.drawPath(t);
    };
    auto star = [&](double cx, double cy, double r) {
        QPainterPath s;
        s.moveTo(cx, cy - r);
        s.quadTo(cx, cy, cx + r, cy);
        s.quadTo(cx, cy, cx, cy + r);
        s.quadTo(cx, cy, cx - r, cy);
        s.quadTo(cx, cy, cx, cy - r);
        p.drawPath(s);
    };
    switch (g) {
    case Glyph::PrevEdit:
        fill();
        tri(19, 6, 8.5, 12, 19, 18);
        p.drawRoundedRect(QRectF(4.5, 5.5, 2.5, 13), 1.2, 1.2);
        break;
    case Glyph::NextEdit:
        fill();
        tri(5, 6, 15.5, 12, 5, 18);
        p.drawRoundedRect(QRectF(17, 5.5, 2.5, 13), 1.2, 1.2);
        break;
    case Glyph::PrevFrame:
        fill();
        tri(18, 5.5, 7, 12, 18, 18.5);
        break;
    case Glyph::NextFrame:
        fill();
        tri(6, 5.5, 17, 12, 6, 18.5);
        break;
    case Glyph::Play:
        fill();
        tri(8, 5, 19, 12, 8, 19);
        break;
    case Glyph::Pause:
        fill();
        p.drawRoundedRect(QRectF(6.5, 5, 4, 14), 1.6, 1.6);
        p.drawRoundedRect(QRectF(13.5, 5, 4, 14), 1.6, 1.6);
        break;
    case Glyph::Loop: {
        stroke();
        QPainterPath a;
        a.moveTo(4, 12); a.lineTo(4, 11); a.quadTo(4, 7, 8, 7); a.lineTo(19, 7);
        p.drawPath(a);
        QPainterPath b;
        b.moveTo(20, 12); b.lineTo(20, 13); b.quadTo(20, 17, 16, 17); b.lineTo(5, 17);
        p.drawPath(b);
        QPainterPath h1; h1.moveTo(16, 4); h1.lineTo(19.5, 7); h1.lineTo(16, 10); p.drawPath(h1);
        QPainterPath h2; h2.moveTo(8, 14); h2.lineTo(4.5, 17); h2.lineTo(8, 20); p.drawPath(h2);
        break;
    }
    case Glyph::Fullscreen: {
        stroke();
        const double pts[4][2] = {{4, 4}, {20, 4}, {20, 20}, {4, 20}};
        for (int i = 0; i < 4; ++i) {
            double x = pts[i][0], y = pts[i][1], sx = x < 12 ? 1 : -1, sy = y < 12 ? 1 : -1;
            QPainterPath q;
            q.moveTo(x, y + sy * 5);
            q.lineTo(x, y + sy * 2);
            q.quadTo(x, y, x + sx * 2, y);
            q.lineTo(x + sx * 5, y);
            p.drawPath(q);
        }
        break;
    }
    case Glyph::Magic:
        fill();
        star(10.5, 13.5, 8.5);
        star(19, 5.5, 3.5);
        break;
    case Glyph::Export: {
        stroke();
        p.drawLine(QPointF(12, 15), QPointF(12, 4));
        QPainterPath h; h.moveTo(8, 8); h.lineTo(12, 4); h.lineTo(16, 8); p.drawPath(h);
        QPainterPath t;
        t.moveTo(8, 11); t.lineTo(7, 11); t.quadTo(5, 11, 5, 13); t.lineTo(5, 18); t.quadTo(5, 20, 7, 20);
        t.lineTo(17, 20); t.quadTo(19, 20, 19, 18); t.lineTo(19, 13); t.quadTo(19, 11, 17, 11); t.lineTo(16, 11);
        p.drawPath(t);
        break;
    }
    case Glyph::Select:
        fill();
        {
            QPainterPath s;
            s.moveTo(6, 4); s.lineTo(6, 18); s.lineTo(9.8, 14.6); s.lineTo(12.6, 20.4); s.lineTo(15, 19.3);
            s.lineTo(12.3, 13.6); s.lineTo(17.4, 13.3); s.closeSubpath();
            p.drawPath(s);
        }
        break;
    case Glyph::Blade:
        stroke();
        p.drawEllipse(QPointF(6, 6.5), 2.6, 2.6);
        p.drawEllipse(QPointF(6, 17.5), 2.6, 2.6);
        p.drawLine(QPointF(8.2, 8), QPointF(20, 17));
        p.drawLine(QPointF(8.2, 16), QPointF(20, 7));
        break;
    case Glyph::Split:
        stroke();
        p.drawLine(QPointF(12, 3), QPointF(12, 21));
        p.drawRoundedRect(QRectF(3.5, 7, 5.5, 10), 2, 2);
        p.drawRoundedRect(QRectF(15, 7, 5.5, 10), 2, 2);
        break;
    case Glyph::Trash: {
        stroke();
        p.drawLine(QPointF(4, 7), QPointF(20, 7));
        QPainterPath h; h.moveTo(9, 7); h.lineTo(9, 5); h.quadTo(9, 4, 10, 4); h.lineTo(14, 4); h.quadTo(15, 4, 15, 5); h.lineTo(15, 7);
        p.drawPath(h);
        QPainterPath b;
        b.moveTo(6, 7); b.lineTo(7, 19); b.quadTo(7.1, 20.5, 8.6, 20.5); b.lineTo(15.4, 20.5); b.quadTo(16.9, 20.5, 17, 19); b.lineTo(18, 7);
        p.drawPath(b);
        p.drawLine(QPointF(10, 11), QPointF(10, 16.5));
        p.drawLine(QPointF(14, 11), QPointF(14, 16.5));
        break;
    }
    case Glyph::Lock:
    case Glyph::Unlock: {
        stroke();
        QPainterPath s;
        s.moveTo(8, 11); s.lineTo(8, 8); s.quadTo(8, 4, 12, 4); s.quadTo(16, 4, 16, 8);
        if (g == Glyph::Lock) s.lineTo(16, 11);
        else s.lineTo(16, 6.5);
        p.drawPath(s);
        fill();
        p.drawRoundedRect(QRectF(5, 11, 14, 9.5), 2.6, 2.6);
        break;
    }
    case Glyph::Eye:
    case Glyph::EyeSlash: {
        stroke();
        QPainterPath e;
        e.moveTo(2.5, 12); e.quadTo(12, 3.5, 21.5, 12); e.quadTo(12, 20.5, 2.5, 12);
        p.drawPath(e);
        if (g == Glyph::Eye) {
            fill();
            p.drawEllipse(QPointF(12, 12), 2.8, 2.8);
        } else {
            p.drawLine(QPointF(4.5, 20), QPointF(19.5, 4));
        }
        break;
    }
    case Glyph::Speaker:
    case Glyph::Mute: {
        fill();
        QPainterPath s;
        s.moveTo(3.5, 9.5); s.lineTo(7.5, 9.5); s.lineTo(12, 5.5); s.lineTo(12, 18.5); s.lineTo(7.5, 14.5); s.lineTo(3.5, 14.5);
        s.closeSubpath();
        p.drawPath(s);
        stroke();
        if (g == Glyph::Speaker) {
            QPainterPath w1; w1.moveTo(15.5, 9); w1.quadTo(17.5, 12, 15.5, 15); p.drawPath(w1);
            QPainterPath w2; w2.moveTo(18.5, 6.5); w2.quadTo(22, 12, 18.5, 17.5); p.drawPath(w2);
        } else {
            p.drawLine(QPointF(15.5, 9.5), QPointF(20.5, 14.5));
            p.drawLine(QPointF(20.5, 9.5), QPointF(15.5, 14.5));
        }
        break;
    }
    case Glyph::Headphones: {
        stroke();
        QPainterPath a;
        a.moveTo(5, 16); a.lineTo(5, 12); a.quadTo(5, 4.5, 12, 4.5); a.quadTo(19, 4.5, 19, 12); a.lineTo(19, 16);
        p.drawPath(a);
        fill();
        p.drawRoundedRect(QRectF(3.8, 13, 4.4, 7), 2, 2);
        p.drawRoundedRect(QRectF(15.8, 13, 4.4, 7), 2, 2);
        break;
    }
    case Glyph::Dots:
        fill();
        for (double x : {5.0, 12.0, 19.0}) p.drawEllipse(QPointF(x, 12), 1.5, 1.5);
        break;
    case Glyph::Plus:
        stroke();
        p.drawLine(QPointF(12, 5), QPointF(12, 19));
        p.drawLine(QPointF(5, 12), QPointF(19, 12));
        break;
    case Glyph::Close:
        stroke();
        p.drawLine(QPointF(6, 6), QPointF(18, 18));
        p.drawLine(QPointF(18, 6), QPointF(6, 18));
        break;
    case Glyph::Snap: {
        stroke();
        QPainterPath u;
        u.moveTo(6, 4); u.lineTo(6, 12); u.quadTo(6, 19.5, 12, 19.5); u.quadTo(18, 19.5, 18, 12); u.lineTo(18, 4);
        p.drawPath(u);
        p.drawLine(QPointF(3.8, 8.5), QPointF(8.2, 8.5));
        p.drawLine(QPointF(15.8, 8.5), QPointF(20.2, 8.5));
        break;
    }
    case Glyph::Filmstrip:
        stroke();
        p.drawRoundedRect(QRectF(3.5, 5, 17, 14), 2.8, 2.8);
        p.drawLine(QPointF(8.5, 5), QPointF(8.5, 19));
        p.drawLine(QPointF(15.5, 5), QPointF(15.5, 19));
        p.drawLine(QPointF(3.5, 12), QPointF(8.5, 12));
        p.drawLine(QPointF(15.5, 12), QPointF(20.5, 12));
        break;
    case Glyph::Sticky:
        stroke();
        p.drawRoundedRect(QRectF(3, 8, 7.5, 8), 2.2, 2.2);
        p.drawRoundedRect(QRectF(13.5, 8, 7.5, 8), 2.2, 2.2);
        p.drawLine(QPointF(10.5, 12), QPointF(13.5, 12));
        break;
    case Glyph::Skim: {
        stroke();
        p.drawLine(QPointF(12, 7), QPointF(12, 20.5));
        fill();
        tri(8.5, 3.5, 15.5, 3.5, 12, 8);
        stroke();
        QPainterPath l; l.moveTo(7.5, 12.5); l.lineTo(4, 15.5); l.lineTo(7.5, 18.5); p.drawPath(l);
        QPainterPath r; r.moveTo(16.5, 12.5); r.lineTo(20, 15.5); r.lineTo(16.5, 18.5); p.drawPath(r);
        break;
    }
    case Glyph::AudioScrub: {
        stroke();
        const double hs[5] = {3, 9, 15, 8, 4};
        for (int i = 0; i < 5; ++i) {
            double x = 4 + i * 4, h = hs[i] / 2;
            p.drawLine(QPointF(x, 12 - h), QPointF(x, 12 + h));
        }
        break;
    }
    case Glyph::Chevron: {  // points right; rotate for other directions
        stroke();
        QPen thick(c, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(thick);
        QPainterPath ch; ch.moveTo(9, 5.5); ch.lineTo(15.5, 12); ch.lineTo(9, 18.5);
        p.drawPath(ch);
        break;
    }
    case Glyph::ZoomFit:
        stroke();
        p.drawEllipse(QPointF(10.5, 10.5), 6, 6);
        p.drawLine(QPointF(15, 15), QPointF(20, 20));
        p.drawLine(QPointF(8, 10.5), QPointF(13, 10.5));
        break;
    }
}

class GlyphEngine : public QIconEngine {
public:
    GlyphEngine(Glyph g, const QColor& fixed) : g_(g), fixed_(fixed) {}
    QIconEngine* clone() const override { return new GlyphEngine(*this); }
    void paint(QPainter* p, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const Palette& pal = themePalette();
        QColor c = fixed_.isValid() ? fixed_ : pal.text;
        if (state == QIcon::On && !fixed_.isValid()) c = systemColors().blue;
        if (mode == QIcon::Disabled) {
            c = fixed_.isValid() ? fixed_ : pal.dim;
            c.setAlphaF(0.4);
        }
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        QRectF r = rect;
        double s = std::min(r.width(), r.height());
        p->translate(r.center().x() - s / 2, r.center().y() - s / 2);
        p->scale(s / 24.0, s / 24.0);
        drawGlyph(*p, g_, c);
        p->restore();
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap pm(size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(&p, QRect(QPoint(), size), mode, state);
        return pm;
    }

private:
    Glyph g_;
    QColor fixed_;
};

}  // namespace

void paint(QPainter& p, Glyph g, const QRectF& target, const QColor& color) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    double s = std::min(target.width(), target.height());
    p.translate(target.center().x() - s / 2, target.center().y() - s / 2);
    p.scale(s / 24.0, s / 24.0);
    drawGlyph(p, g, color);
    p.restore();
}

QIcon icon(Glyph g, const QColor& fixed) { return QIcon(new GlyphEngine(g, fixed)); }

}  // namespace Icons
}  // namespace editroom
