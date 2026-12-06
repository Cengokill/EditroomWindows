#include "ui/TimelineWidget.h"

#include "ui/AppSettings.h"
#include "ui/AudioEngine.h"
#include "ui/EditOps.h"
#include "ui/Icons.h"
#include "ui/MediaServices.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QDragEnterEvent>
#include <QDir>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QInputDialog>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QUrl>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace editroom {
namespace {

constexpr int kCaptionH = 26;
constexpr double kEdge = 6;

QColor withAlpha(QColor c, int a) {
    c.setAlpha(a);
    return c;
}

bool sameKind(TrackKind k, ClipKind c) { return k == trackKindOf(c); }

}  // namespace

TimelineWidget::TimelineWidget(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setAcceptDrops(true);
    setMinimumHeight(150);
    setFocusPolicy(Qt::ClickFocus);
    connect(&AppSettings::instance(), &AppSettings::changed, this, qOverload<>(&QWidget::update));
    connect(&MediaServices::get(), &MediaServices::assetReady, this, qOverload<>(&QWidget::update));
}

void TimelineWidget::setDoc(EditorDoc* doc) {
    if (doc_) doc_->disconnect(this);
    doc_ = doc;
    if (!doc_) {
        update();
        return;
    }
    connect(doc_, &EditorDoc::changed, this, [this] {
        emit viewChanged();
        update();
    });
    connect(doc_, &EditorDoc::selectionChanged, this, qOverload<>(&QWidget::update));
    connect(doc_, &EditorDoc::timeChanged, this, [this](double) { updatePlayhead(); });
    emit viewChanged();
    update();
}

// Moving the playhead only invalidates a thin stripe around its old and new position, not the whole timeline.
void TimelineWidget::updatePlayhead() {
    if (!doc_) return;
    int now = (int)std::lround(xAt(doc_->time()));
    for (int x : {paintedPlayheadX_, now})
        if (x > -100000) update(QRect(x - 9, 0, 19, height()));
    // The playhead is at the end of the view: the scroll follows it elsewhere, which repaints everything.
}

void TimelineWidget::setTool(Tool t) {
    tool_ = t;
    setCursor(t == Tool::blade ? Qt::CrossCursor : Qt::ArrowCursor);
}

int TimelineWidget::contentWidth() const {
    double total = doc_ ? doc_->project().duration() : 0;
    double view = laneWidth() / pps_;
    return (int)((std::max(total + 10, view)) * pps_);
}

int TimelineWidget::contentHeight() const {
    int h = 0;
    for (const Row& r : rows()) h += r.h;
    return h + 12;
}

void TimelineWidget::setScrollX(int px) {
    int maxScroll = std::max(0, contentWidth() - laneWidth());
    px = std::clamp(px, 0, maxScroll);
    if (px == scrollX_) return;
    scrollX_ = px;
    emit viewChanged();
    update();
}

void TimelineWidget::setScrollY(int px) {
    int maxScroll = std::max(0, contentHeight() - (height() - rulerHeight));
    px = std::clamp(px, 0, maxScroll);
    if (px == scrollY_) return;
    scrollY_ = px;
    emit viewChanged();
    update();
}

void TimelineWidget::setTrackHeight(int h) {
    trackH_ = std::clamp(h, 30, 140);
    setScrollY(scrollY_);
    emit viewChanged();
    update();
}

void TimelineWidget::setPps(double pps, double anchorTime) {
    pps = std::clamp(pps, 2.0, 4000.0);
    double anchorX = anchorTime >= 0 ? xAt(anchorTime) : -1;
    pps_ = pps;
    if (anchorTime >= 0) scrollX_ = std::max(0, (int)(headerWidth + anchorTime * pps_ - anchorX));
    setScrollX(scrollX_);
    emit viewChanged();
    update();
}

void TimelineWidget::zoomBy(double factor) {
    double anchor = doc_ ? doc_->time() : 0;
    double x = xAt(anchor);
    if (x < headerWidth || x > width()) anchor = timeAt(headerWidth + laneWidth() / 2);
    setPps(pps_ * factor, anchor);
}

void TimelineWidget::zoomFit() {
    double total = doc_ ? doc_->project().duration() : 0;
    if (total <= 0.1) total = 10;
    pps_ = std::clamp((laneWidth() - 40) / total, 2.0, 4000.0);
    scrollX_ = 0;
    emit viewChanged();
    update();
}

void TimelineWidget::followPlayhead() {
    if (!doc_) return;
    double x = xAt(doc_->time());
    if (x > width() - 40 || x < headerWidth) setScrollX((int)(doc_->time() * pps_ - laneWidth() * 0.2));
}

void TimelineWidget::resizeEvent(QResizeEvent*) { emit viewChanged(); }

std::vector<TimelineWidget::Row> TimelineWidget::rows() const {
    std::vector<Row> out;
    if (!doc_) return out;
    const Project& p = doc_->project();
    int y = rulerHeight - scrollY_;
    out.push_back({Row::caption, 0, nullptr, y, kCaptionH});
    y += kCaptionH;
    for (int i = (int)p.videoTracks.size() - 1; i >= 0; --i) {
        out.push_back({Row::video, i, &p.videoTracks[i], y, trackH_});
        y += trackH_;
    }
    for (int i = 0; i < (int)p.audioTracks.size(); ++i) {
        out.push_back({Row::audio, i, &p.audioTracks[i], y, trackH_});
        y += trackH_;
    }
    return out;
}

QString TimelineWidget::trackLabel(const Row& r) const {
    if (r.kind == Row::caption) return "C1";
    if (!r.track->name.empty()) return QString::fromStdString(r.track->name);
    return (r.kind == Row::video ? "V" : "A") + QString::number(r.index + 1);
}

TimelineWidget::Buttons TimelineWidget::buttons(const Row& r) const {
    Buttons b;
    double y = r.y;
    b.name = QRectF(10, y + 4, 84, 18);
    b.menu = QRectF(headerWidth - 28, y + 4, 20, 18);
    double by = y + r.h - 26;
    if (r.kind == Row::video || r.kind == Row::caption) {
        b.eye = QRectF(10, r.kind == Row::caption ? y + 4 : by, 24, 20);
        if (r.kind == Row::caption) b.name = QRectF(40, y + 4, 60, 18);
        b.lock = QRectF(38, by, 24, 20);
    } else {
        b.mute = QRectF(10, by, 24, 20);
        b.solo = QRectF(38, by, 24, 20);
        b.db = QRectF(66, by, 52, 20);
        b.meter = QRectF(124, by + 4, headerWidth - 124 - 12, 12);
    }
    return b;
}

QRectF TimelineWidget::clipRect(const Clip& c, const Row& r) const {
    double x = xAt(c.start);
    double w = std::max(2.0, c.duration * pps_);
    return QRectF(x, r.y + 3, w, r.h - 6);
}

void TimelineWidget::paintEvent(QPaintEvent* event) {
    QPainter p(this);
    const Palette& pal = themePalette();
    dirty_ = QRectF(event->rect());
    p.fillRect(event->rect(), pal.track);
    if (!doc_) return;
    const Project& project = doc_->project();
    auto rowList = rows();
    QRect lanes(headerWidth, rulerHeight, width() - headerWidth, height() - rulerHeight);

    // Lanes
    p.save();
    p.setClipRect(lanes);
    int k = 0;
    for (const Row& r : rowList) {
        QColor bg = (k++ % 2) ? pal.track : pal.panel;
        p.fillRect(QRectF(headerWidth, r.y, width() - headerWidth, r.h), bg);
        p.setPen(pal.border);
        p.drawLine(headerWidth, r.y + r.h, width(), r.y + r.h);
        if (r.kind == Row::caption) {
            p.setPen(pal.dim);
            p.setFont(QFont(font().family(), 8));
            if (!project.captions || !project.captions->hidden)
                p.drawText(QRectF(xAt(0) + 6, r.y, 300, r.h), Qt::AlignVCenter, "Subtitles — select to edit style");
            if (doc_->captionsSelected) {
                p.setPen(QPen(pal.accent, 1));
                p.drawRect(QRectF(headerWidth + 1, r.y + 1, width() - headerWidth - 2, r.h - 2));
            }
        }
    }
    // In/out range
    if (project.inPoint || project.outPoint) {
        double a = project.inPoint ? xAt(*project.inPoint) : headerWidth;
        double b = project.outPoint ? xAt(*project.outPoint) : width();
        p.fillRect(QRectF(std::max<double>(a, headerWidth), rulerHeight, std::max(0.0, b - std::max<double>(a, headerWidth)), height() - rulerHeight), withAlpha(pal.accent, 22));
    }
    // Clips
    for (const Row& r : rowList) {
        if (r.kind == Row::caption) continue;
        if (r.y + r.h < rulerHeight || r.y > height()) continue;
        bool dim = r.track->hidden || (r.kind == Row::audio && !project.isAudible(*r.track));
        p.save();
        p.setClipRect(QRectF(headerWidth, std::max(r.y, rulerHeight), width() - headerWidth, r.h));
        if (dim) p.setOpacity(0.45);
        for (const Clip& c : project.clips) {
            if (c.trackID != r.track->id) continue;
            QRectF box = clipRect(c, r);
            if (box.right() < headerWidth || box.left() > width()) continue;
            if (box.right() < dirty_.left() || box.left() > dirty_.right() || box.bottom() < dirty_.top() || box.top() > dirty_.bottom()) continue;  // outside the repaint region
            paintClip(p, c, r, box);
        }
        p.restore();
        if (r.track->locked) {
            p.save();
            p.setClipRect(QRectF(headerWidth, std::max(r.y, rulerHeight), width() - headerWidth, r.h));
            p.setPen(QPen(withAlpha(pal.dim, 60), 1));
            for (int x = headerWidth - r.h; x < width(); x += 10) p.drawLine(x, r.y + r.h, x + r.h, r.y);
            p.restore();
        }
    }
    // Drop indicator
    if (dropTime_ >= 0) {
        p.setPen(QPen(pal.accent, 2, Qt::DashLine));
        p.drawLine(QPointF(xAt(dropTime_), rulerHeight), QPointF(xAt(dropTime_), height()));
    }
    if (snapGuide_ >= 0) {
        p.setPen(QPen(QColor("#FFD43B"), 1));
        p.drawLine(QPointF(xAt(snapGuide_), rulerHeight), QPointF(xAt(snapGuide_), height()));
    }
    if (drag_ == Drag::marquee) {
        p.setPen(QPen(pal.accent, 1));
        p.setBrush(withAlpha(pal.accent, 30));
        p.drawRect(marquee_);
    }
    // Skim line
    if (hoverTime_ >= 0 && AppSettings::instance().skim && drag_ == Drag::none) {
        p.setPen(QPen(withAlpha(pal.text, 90), 1));
        p.drawLine(QPointF(xAt(hoverTime_), rulerHeight), QPointF(xAt(hoverTime_), height()));
    }
    p.restore();

    // Headers
    if (dirty_.left() <= headerWidth + 1) {
        p.save();
        p.setClipRect(QRect(0, rulerHeight, headerWidth, height() - rulerHeight));
        p.fillRect(QRect(0, rulerHeight, headerWidth, height() - rulerHeight), pal.panelAlt);
        for (const Row& r : rowList)
            if (r.y + r.h >= rulerHeight && r.y <= height()) paintHeader(p, r);
        p.restore();
        p.setPen(pal.border);
        p.drawLine(headerWidth, 0, headerWidth, height());
    }

    paintRuler(p);

    // Playhead
    double px = xAt(doc_->time());
    paintedPlayheadX_ = (int)std::lround(px);
    if (px >= headerWidth - 1 && px <= width()) {
        p.setPen(QPen(pal.accent, 1.5));
        p.drawLine(QPointF(px, 0), QPointF(px, height()));
        QPainterPath tri;
        tri.moveTo(px - 6, 2);
        tri.lineTo(px + 6, 2);
        tri.lineTo(px + 6, 12);
        tri.lineTo(px, 20);
        tri.lineTo(px - 6, 12);
        tri.closeSubpath();
        p.fillPath(tri, pal.accent);
    }
    Q_UNUSED(event);
}

void TimelineWidget::paintRuler(QPainter& p) {
    const Palette& pal = themePalette();
    const Project& project = doc_->project();
    p.fillRect(QRect(0, 0, width(), rulerHeight), pal.panelAlt);
    p.setPen(pal.border);
    p.drawLine(0, rulerHeight - 1, width(), rulerHeight - 1);
    // Corner: + Video / + Audio
    p.setFont(QFont(font().family(), 8));
    auto corner = [&](QRectF r, const QString& text) {
        bool hov = r.contains(uiHover_);
        QLinearGradient gr(r.topLeft(), r.bottomLeft());
        QColor top = hov ? pal.hover.lighter(112) : pal.field.lighter(112), bot = hov ? pal.hover : pal.field;
        gr.setColorAt(0, top);
        gr.setColorAt(1, bot);
        QColor bd = pal.border;
        bd.setAlphaF(0.8);
        p.setPen(QPen(bd, 1));
        p.setBrush(gr);
        p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
        Icons::paint(p, Glyph::Plus, QRectF(r.left() + 8, r.top() + 4.5, 11, 11), systemColors().blue);
        p.setPen(pal.text);
        p.drawText(QRectF(r.left() + 20, r.top(), r.width() - 24, r.height()), Qt::AlignCenter, text);
    };
    corner(QRectF(8, 4, 74, 20), "Video");
    corner(QRectF(88, 4, 74, 20), "Audio");
    p.save();
    p.setClipRect(QRect(headerWidth, 0, width() - headerWidth, rulerHeight));
    // Ticks: pick a step that keeps labels about 90 px apart.
    static const double steps[] = {1.0 / 30, 1.0 / 15, 1.0 / 6, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800, 3600};
    double step = steps[16];
    for (double s : steps)
        if (s * pps_ >= 90) {
            step = s;
            break;
        }
    double t0 = std::floor(timeAt(std::max<double>(headerWidth, dirty_.left() - 120)) / step) * step;  // only the repainted part
    p.setPen(pal.dim);
    for (double t = std::max(0.0, t0); xAt(t) < std::min<double>(width(), dirty_.right() + 120); t += step) {
        double x = xAt(t);
        p.drawLine(QPointF(x, rulerHeight - 9), QPointF(x, rulerHeight - 1));
        p.drawText(QPointF(x + 4, rulerHeight - 12), formatTimecode(t, project.fps, AppSettings::instance().smpteTimecode).left(step < 1 ? 11 : 8));
        double sub = step / 5;
        for (int i = 1; i < 5; ++i) {
            double xs = xAt(t + sub * i);
            p.drawLine(QPointF(xs, rulerHeight - 4), QPointF(xs, rulerHeight - 1));
        }
    }
    // Markers
    if (project.markers)
        for (const Marker& m : *project.markers) {
            double x = xAt(m.time);
            QColor c = QColor::fromRgb(Marker::hex(m.tint));
            QPainterPath flag;
            flag.moveTo(x, rulerHeight - 2);
            flag.lineTo(x - 5, rulerHeight - 12);
            flag.lineTo(x + 5, rulerHeight - 12);
            flag.closeSubpath();
            p.fillPath(flag, c);
        }
    // In / Out
    auto bracket = [&](double t, bool in) {
        double x = xAt(t);
        p.setPen(QPen(pal.accent, 2));
        p.drawLine(QPointF(x, 2), QPointF(x, rulerHeight - 2));
        p.drawLine(QPointF(x, 2), QPointF(x + (in ? 6 : -6), 2));
        p.drawLine(QPointF(x, rulerHeight - 2), QPointF(x + (in ? 6 : -6), rulerHeight - 2));
    };
    if (project.inPoint) bracket(*project.inPoint, true);
    if (project.outPoint) bracket(*project.outPoint, false);
    p.restore();
}

void TimelineWidget::paintHeader(QPainter& p, const Row& r) {
    const Palette& pal = themePalette();
    const Project& project = doc_->project();
    p.setPen(pal.border);
    p.drawLine(0, r.y + r.h, headerWidth, r.y + r.h);
    Buttons b = buttons(r);
    QFont small(font().family(), 8);
    p.setFont(QFont(font().family(), 9, QFont::DemiBold));
    p.setPen(pal.text);
    p.drawText(b.name, Qt::AlignVCenter | Qt::AlignLeft, trackLabel(r));
    // iOS-style glyph button: soft gradient pill, system-color fill when active, hover/pressed feedback.
    auto button = [&](QRectF rect, Glyph glyph, bool on, QColor onColor) {
        bool hov = rect.contains(uiHover_);
        bool down = hov && (QGuiApplication::mouseButtons() & Qt::LeftButton);
        QRectF rr = rect.adjusted(0.5, 0.5, -0.5, -0.5);
        QLinearGradient gr(rr.topLeft(), rr.bottomLeft());
        if (on) {
            gr.setColorAt(0, onColor.lighter(down ? 100 : 118));
            gr.setColorAt(1, down ? onColor.darker(115) : onColor);
        } else {
            QColor base = hov ? pal.hover : pal.field;
            gr.setColorAt(0, base.lighter(down ? 100 : 112));
            gr.setColorAt(1, down ? base.darker(115) : base);
        }
        QColor bd = on ? onColor.darker(125) : pal.border;
        bd.setAlphaF(0.8);
        p.setPen(QPen(bd, 1));
        p.setBrush(gr);
        p.drawRoundedRect(rr, 6, 6);
        QColor ic = on ? QColor(Qt::white) : (hov ? pal.text : pal.dim);
        double s = std::min(rr.width(), rr.height()) - 6;
        Icons::paint(p, glyph, QRectF(rr.center().x() - s / 2, rr.center().y() - s / 2, s, s), ic);
    };
    auto dots = [&](QRectF rect) {
        bool hov = rect.contains(uiHover_);
        if (hov) {
            p.setPen(Qt::NoPen);
            p.setBrush(pal.hover);
            p.drawRoundedRect(rect, 6, 6);
        }
        Icons::paint(p, Glyph::Dots, QRectF(rect.center().x() - 8, rect.center().y() - 8, 16, 16), hov ? pal.text : pal.dim);
    };
    if (r.kind == Row::caption) {
        bool hidden = project.captions && project.captions->hidden;
        button(b.eye, hidden ? Glyph::EyeSlash : Glyph::Eye, hidden, systemColors().gray);
        return;
    }
    dots(b.menu);
    if (r.kind == Row::video) {
        button(b.eye, r.track->hidden ? Glyph::EyeSlash : Glyph::Eye, r.track->hidden, systemColors().gray);
        button(b.lock, r.track->locked ? Glyph::Lock : Glyph::Unlock, r.track->locked, systemColors().orange);
    } else {
        button(b.mute, r.track->muted ? Glyph::Mute : Glyph::Speaker, r.track->muted, systemColors().red);
        button(b.solo, Glyph::Headphones, r.track->solo, systemColors().blue);
        {
            QRectF rr = b.db.adjusted(0.5, 0.5, -0.5, -0.5);
            QColor bd = pal.border;
            bd.setAlphaF(0.8);
            p.setPen(QPen(bd, 1));
            p.setBrush(b.db.contains(uiHover_) ? pal.hover : pal.field);
            p.drawRoundedRect(rr, 6, 6);
        }
        p.setPen(pal.text);
        p.setFont(small);
        p.drawText(b.db, Qt::AlignCenter, formatDb(r.track->gainDB).c_str());
        // Level meter (live output level on audible tracks)
        p.setPen(Qt::NoPen);
        p.setBrush(pal.field);
        p.drawRoundedRect(b.meter, 3, 3);
        float l = 0, rr = 0;
        AudioEngine::get().levels(l, rr);
        double level = std::max(l, rr);
        if (project.isAudible(*r.track) && level > 0) {
            double db = 20 * std::log10(std::max(1e-5, level));
            double frac = clampd((db + 60) / 60, 0, 1);
            QColor c = db > -3 ? QColor("#E5484D") : db > -12 ? QColor("#F5C542") : QColor("#46B16E");
            p.setBrush(c);
            p.drawRoundedRect(QRectF(b.meter.left(), b.meter.top(), b.meter.width() * frac, b.meter.height()), 3, 3);
        }
        if (r.track->duckUnder) {
            p.setPen(pal.dim);
            p.setFont(QFont(font().family(), 7));
            p.drawText(QRectF(10, r.y + 24, headerWidth - 20, 14), Qt::AlignVCenter, QString("Duck %1 dB").arg(r.track->duckDB, 0, 'f', 0));
        }
    }
}

void TimelineWidget::paintClip(QPainter& p, const Clip& c, const Row& r, const QRectF& box) {
    const Palette& pal = themePalette();
    const Project& project = doc_->project();
    bool selected = doc_->isSelected(c.id);
    QColor base = c.kind == ClipKind::audio ? pal.clipAudio : c.kind == ClipKind::text ? pal.clipText : c.kind == ClipKind::solid ? pal.clipSolid : pal.clipVideo;
    if (c.kind == ClipKind::solid) {
        base = QColor::fromRgbF(clampd(c.color.r, 0, 1), clampd(c.color.g, 0, 1), clampd(c.color.b, 0, 1));
    }
    const MediaAsset* asset = project.asset(c.assetID);
    bool missing = asset && MediaServices::get().failed(asset->id);
    if (missing) base = QColor("#8B2E2E");
    const QRectF visFull = box.intersected(QRectF(headerWidth, r.y, width() - headerWidth, r.h));  // visible part of the clip (layout of the label)
    QRectF vis = visFull.intersected(dirty_);  // part actually repainted: limits the filmstrip and waveform work only
    p.setPen(Qt::NoPen);
    p.setBrush(base);
    p.drawRoundedRect(box, 4, 4);
    const double band = 16;
    auto& settings = AppSettings::instance();
    // Filmstrip
    if (settings.strip && asset && (c.kind == ClipKind::video || c.kind == ClipKind::image) && box.height() > 34 && !missing) {
        auto strip = MediaServices::get().filmstrip(asset->id);
        if (!strip.isEmpty()) {
            double th = box.height() - band - 2;
            double tw = th * strip[0].width() / std::max(1, strip[0].height());
            p.save();
            p.setClipRect(vis.adjusted(0, band, 0, 0));
            double len = std::max(0.001, asset->duration);
            // Tiles stay aligned to the clip's left edge, whatever part is being repainted.
            double firstX = box.left() + std::floor(std::max(0.0, vis.left() - box.left()) / tw) * tw;
            for (double x = firstX; x < std::min(box.right(), vis.right()); x += tw) {
                double local = (x + tw / 2 - box.left()) / pps_;
                double src = c.isFreeze() ? c.sourceStart : c.sourceStart + local * c.speed;
                int idx = asset->kind == MediaKind::image ? 0 : std::clamp((int)(src / len * strip.size()), 0, (int)strip.size() - 1);
                p.drawImage(QRectF(x, box.top() + band, tw, th), strip[idx]);
            }
            p.restore();
        }
    }
    // Waveform
    if (c.kind == ClipKind::audio && asset && box.height() > 24 && !missing) {
        if (auto wf = MediaServices::get().waveform(asset->id)) {
            p.save();
            p.setClipRect(vis.adjusted(0, band, 0, 0));
            double mid = box.top() + band + (box.height() - band) / 2, amp = (box.height() - band - 4) / 2;
            double gain = dbToLinear(c.gainDB);
            p.setPen(QPen(QColor(255, 255, 255, 170), 1));
            for (double x = box.left() + std::floor(std::max(0.0, vis.left() - box.left())); x < std::min(box.right(), vis.right()); x += 1) {
                double t0 = c.start + (x - box.left()) / pps_, t1 = c.start + (x + 1 - box.left()) / pps_;
                int a = (int)(c.sourceTime(std::min(t0, c.end())) * wf->peaksPerSecond), b = (int)(c.sourceTime(std::min(t1, c.end())) * wf->peaksPerSecond);
                if (a > b) std::swap(a, b);
                float peak = 0;
                for (int i = std::max(0, a); i <= std::min((int)wf->peaks.size() - 1, std::max(a, b)); ++i) peak = std::max(peak, wf->peaks[i]);
                double h = std::min(amp, peak * gain * amp);
                p.drawLine(QPointF(x, mid - h), QPointF(x, mid + h));
            }
            p.restore();
        }
    }
    // Fades
    p.setPen(QPen(QColor(255, 255, 255, 190), 1));
    if (c.fadeIn > 0) {
        double w = c.fadeIn * pps_;
        p.drawLine(QPointF(box.left(), box.bottom() - 1), QPointF(box.left() + w, box.top() + band));
    }
    if (c.fadeOut > 0) {
        double w = c.fadeOut * pps_;
        p.drawLine(QPointF(box.right() - w, box.top() + band), QPointF(box.right(), box.bottom() - 1));
    }
    if (c.transitionIn) {
        double w = std::min(box.width(), c.transitionIn->duration * pps_);
        p.fillRect(QRectF(box.left(), box.top(), w, 4), QColor("#FFD43B"));
    }
    // Label band
    p.save();
    p.setClipRect(visFull);
    p.fillRect(QRectF(box.left(), box.top(), box.width(), band), QColor(0, 0, 0, 110));
    QString label;
    if (c.kind == ClipKind::text) label = QString::fromStdString(c.text.string).replace('\n', ' ');
    else if (c.kind == ClipKind::solid) label = "Solid";
    else label = asset ? QString::fromStdString(asset->name) : "Clip";
    QStringList badges;
    if (c.isFreeze()) badges << "Freeze";
    if (c.playsBackwards()) badges << "◀ Rev";
    if (c.isRamped()) badges << "Ramp";
    else if (std::abs(c.speed - 1) > 1e-3 && usesSource(c.kind)) badges << QString("%1%").arg(c.speed * 100, 0, 'f', 0);
    if (c.linkID && c.kind == ClipKind::audio) label += "";
    if (missing) badges << "Missing";
    p.setFont(QFont(font().family(), 8));
    p.setPen(Qt::white);
    QString text = label + (badges.isEmpty() ? "" : "  · " + badges.join(" · "));
    p.drawText(QRectF(std::max(box.left(), visFull.left()) + 5, box.top(), box.right() - std::max(box.left(), visFull.left()) - 8, band), Qt::AlignVCenter, text);
    p.restore();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(selected ? pal.accent : QColor(0, 0, 0, 120), selected ? 2 : 1));
    p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
}

TimelineWidget::Hit TimelineWidget::hitTest(const QPointF& pt) const {
    Hit h;
    if (!doc_) return h;
    h.time = timeAt(pt.x());
    if (pt.y() < rulerHeight) {
        h.kind = Hit::ruler;
        return h;
    }
    auto rowList = rows();
    for (int i = 0; i < (int)rowList.size(); ++i) {
        const Row& r = rowList[i];
        if (pt.y() < r.y || pt.y() >= r.y + r.h) continue;
        h.row = i;
        if (pt.x() < headerWidth) {
            h.kind = Hit::header;
            return h;
        }
        h.kind = Hit::lane;
        if (r.kind == Row::caption) return h;
        const Project& project = doc_->project();
        // Topmost (last drawn) wins.
        for (int k = (int)project.clips.size() - 1; k >= 0; --k) {
            const Clip& c = project.clips[k];
            if (c.trackID != r.track->id) continue;
            QRectF box = clipRect(c, r);
            if (!box.contains(pt)) continue;
            h.kind = Hit::clip;
            h.clipId = c.id;
            h.zone = Hit::body;
            if (box.width() >= 18) {
                if (pt.x() - box.left() < kEdge) h.zone = Hit::left;
                else if (box.right() - pt.x() < kEdge) h.zone = Hit::right;
            }
            return h;
        }
        return h;
    }
    return h;
}

double TimelineWidget::snapped(double t, const std::vector<Uuid>& ignore, bool) const {
    snapGuide_ = -1;
    if (!AppSettings::instance().snap || !doc_) return t;
    double best = 8.0 / pps_, target = t;
    bool found = false;
    auto consider = [&](double c) {
        double d = std::abs(c - t);
        if (d < best) {
            best = d;
            target = c;
            found = true;
        }
    };
    const Project& project = doc_->project();
    consider(0);
    consider(doc_->time());
    for (const Clip& c : project.clips) {
        if (std::find(ignore.begin(), ignore.end(), c.id) != ignore.end()) continue;
        consider(c.start);
        consider(c.end());
    }
    if (project.markers)
        for (const Marker& m : *project.markers) consider(m.time);
    if (project.inPoint) consider(*project.inPoint);
    if (project.outPoint) consider(*project.outPoint);
    if (found) snapGuide_ = target;
    return target;
}

void TimelineWidget::updateCursor(const Hit& h, const QPointF&) {
    if (tool_ == Tool::blade) {
        setCursor(Qt::CrossCursor);
        return;
    }
    if (h.kind == Hit::clip && (h.zone == Hit::left || h.zone == Hit::right)) setCursor(Qt::SizeHorCursor);
    else setCursor(Qt::ArrowCursor);
}

void TimelineWidget::emitContext(const QPoint& global, const Hit& hit) {
    TimelineContext ctx;
    ctx.global = global;
    ctx.time = hit.time;
    auto rowList = rows();
    if (hit.kind == Hit::ruler) {
        ctx.where = TimelineContext::Where::ruler;
    } else if (hit.row >= 0) {
        const Row& r = rowList[hit.row];
        if (r.kind == Row::caption) ctx.where = TimelineContext::Where::captions;
        else {
            ctx.track = r.track->id;
            if (hit.kind == Hit::header) ctx.where = TimelineContext::Where::header;
            else if (hit.kind == Hit::clip) {
                ctx.where = TimelineContext::Where::clip;
                ctx.clip = hit.clipId;
            } else {
                bool later = false;
                for (const Clip& c : doc_->project().clips)
                    if (c.trackID == r.track->id && c.start > hit.time) later = true;
                ctx.where = later ? TimelineContext::Where::gap : TimelineContext::Where::lane;
            }
        }
    }
    emit contextRequested(ctx);
}

void TimelineWidget::mousePressEvent(QMouseEvent* e) {
    if (!doc_) return;
    setFocus();
    Hit hit = hitTest(e->position());
    if (e->button() == Qt::RightButton) {
        if (hit.kind == Hit::clip && !doc_->isSelected(hit.clipId)) {
            std::vector<Uuid> ids{hit.clipId};
            int i = doc_->project().indexOf(hit.clipId);
            if (i >= 0 && doc_->project().clips[i].linkID)
                for (const Clip& c : doc_->project().clips)
                    if (c.linkID == doc_->project().clips[i].linkID && c.id != hit.clipId) ids.push_back(c.id);
            doc_->select(ids);
        }
        emitContext(e->globalPosition().toPoint(), hit);
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    press_ = e->position();
    pressTime_ = hit.time;
    dragMoved_ = false;
    auto rowList = rows();

    if (hit.kind == Hit::ruler) {
        if (e->position().x() < headerWidth) {
            if (QRectF(8, 4, 74, 20).contains(e->position())) emit addTrackRequested(true);
            else if (QRectF(88, 4, 74, 20).contains(e->position())) emit addTrackRequested(false);
            return;
        }
        drag_ = Drag::playhead;
        double t = snapped(std::max(0.0, hit.time), {});
        doc_->seek(doc_->project().snapFrame(t));
        emit scrubbed(doc_->time());
        return;
    }
    if (hit.kind == Hit::header) {
        const Row& r = rowList[hit.row];
        Buttons b = buttons(r);
        QPointF pos = e->position();
        if (r.kind == Row::caption) {
            if (b.eye.contains(pos)) doc_->edit([](Project& p) {
                    if (!p.captions) p.captions = CaptionTrack{};
                    p.captions->hidden = !p.captions->hidden;
                });
            else {
                doc_->select({});
                doc_->captionsSelected = true;
                emit doc_->selectionChanged();
            }
            return;
        }
        Uuid id = r.track->id;
        if (b.menu.contains(pos)) emit trackMenuRequested(e->globalPosition().toPoint(), id);
        else if (r.kind == Row::video && b.eye.contains(pos)) doc_->edit([&](Project& p) {
                for (auto& t : p.videoTracks)
                    if (t.id == id) t.hidden = !t.hidden;
            });
        else if (r.kind == Row::video && b.lock.contains(pos)) doc_->edit([&](Project& p) {
                for (auto& t : p.videoTracks)
                    if (t.id == id) t.locked = !t.locked;
            });
        else if (r.kind == Row::audio && b.mute.contains(pos)) doc_->edit([&](Project& p) {
                for (auto& t : p.audioTracks)
                    if (t.id == id) t.muted = !t.muted;
            });
        else if (r.kind == Row::audio && b.solo.contains(pos)) doc_->edit([&](Project& p) {
                for (auto& t : p.audioTracks)
                    if (t.id == id) t.solo = !t.solo;
            });
        else if (r.kind == Row::audio && b.db.contains(pos)) {
            drag_ = Drag::gain;
            gainOrig_ = r.track->gainDB;
            gainRow_ = hit.row;
        }
        return;
    }
    if (hit.kind == Hit::lane && hit.row >= 0 && rowList[hit.row].kind == Row::caption) {
        doc_->select({});
        doc_->captionsSelected = true;
        emit doc_->selectionChanged();
        return;
    }

    bool ctrl = e->modifiers() & Qt::ControlModifier;
    bool shift = e->modifiers() & Qt::ShiftModifier;
    if (hit.kind == Hit::clip) {
        const Project& project = doc_->project();
        if (tool_ == Tool::blade) {
            double t = project.snapFrame(snapped(hit.time, {}));
            snapGuide_ = -1;
            ops::splitClipAt(*doc_, hit.clipId, t);
            return;
        }
        int ci = project.indexOf(hit.clipId);
        if (ci < 0) return;
        std::vector<Uuid> group{hit.clipId};
        if (project.clips[ci].linkID && !(e->modifiers() & Qt::AltModifier))
            for (const Clip& c : project.clips)
                if (c.linkID == project.clips[ci].linkID && c.id != hit.clipId) group.push_back(c.id);
        if (ctrl || shift) {
            if (doc_->isSelected(hit.clipId)) {
                auto sel = doc_->selection;
                sel.erase(std::remove_if(sel.begin(), sel.end(), [&](const Uuid& id) { return std::find(group.begin(), group.end(), id) != group.end(); }), sel.end());
                doc_->select(sel);
                return;
            }
            auto sel = doc_->selection;
            for (auto& id : group) sel.push_back(id);
            doc_->select(sel);
        } else if (!doc_->isSelected(hit.clipId)) {
            doc_->select(group);
        }
        primary_ = hit.clipId;
        origStart_.clear();
        origEnd_.clear();
        origSource_.clear();
        for (const Uuid& id : doc_->selection) {
            int i = project.indexOf(id);
            if (i < 0) continue;
            origStart_[id] = project.clips[i].start;
            origEnd_[id] = project.clips[i].end();
            origSource_[id] = project.clips[i].sourceStart;
        }
        if (hit.zone == Hit::left || hit.zone == Hit::right) {
            drag_ = hit.zone == Hit::left ? Drag::trimLeft : Drag::trimRight;
            // Trim moves the whole linked group; the selection becomes the group.
            std::vector<Uuid> trimGroup = group;
            doc_->select(trimGroup);
            origStart_.clear();
            origEnd_.clear();
            origSource_.clear();
            for (const Uuid& id : trimGroup) {
                int i = project.indexOf(id);
                if (i < 0) continue;
                origStart_[id] = project.clips[i].start;
                origEnd_[id] = project.clips[i].end();
                origSource_[id] = project.clips[i].sourceStart;
            }
            trimOrigEdge_ = hit.zone == Hit::left ? project.clips[ci].start : project.clips[ci].end();
        } else {
            drag_ = Drag::move;
        }
        return;
    }
    // Empty lane: marquee.
    if (!ctrl && !shift) doc_->select({});
    drag_ = Drag::marquee;
    marquee_ = QRectF(e->position(), QSizeF(0, 0));
}

void TimelineWidget::mouseMoveEvent(QMouseEvent* e) {
    if (!doc_) return;
    QPointF pos = e->position();
    Hit hit = hitTest(pos);
    const Project& project = doc_->project();
    if (drag_ == Drag::none) {
        updateCursor(hit, pos);
        bool uiZone = pos.x() < headerWidth || pos.y() < rulerHeight;
        if (uiZone || uiHover_.x() >= 0) {
            uiHover_ = uiZone ? pos : QPointF(-1, -1);
            update(QRect(0, 0, headerWidth + 1, height()));
        }
        double t = (pos.x() >= headerWidth && pos.y() >= 0) ? std::max(0.0, timeAt(pos.x())) : -1;
        if (t != hoverTime_) {
            int oldX = hoverTime_ >= 0 ? (int)std::lround(xAt(hoverTime_)) : -100000;
            hoverTime_ = t;
            emit skimRequested(AppSettings::instance().skim ? t : -1);
            // Only the skim line moved: repaint its old and new stripe.
            for (int x : {oldX, t >= 0 ? (int)std::lround(xAt(t)) : -100000})
                if (x > -100000) update(QRect(x - 2, rulerHeight, 5, height() - rulerHeight));
        }
        return;
    }
    if (!(e->buttons() & Qt::LeftButton)) return;
    if ((pos - press_).manhattanLength() > 3) dragMoved_ = true;
    auto rowList = rows();

    if (drag_ == Drag::playhead) {
        double t = snapped(std::max(0.0, timeAt(pos.x())), {});
        doc_->seek(project.snapFrame(t));
        emit scrubbed(doc_->time());
        if (pos.x() > width() - 20) setScrollX(scrollX_ + 20);
        else if (pos.x() < headerWidth + 20) setScrollX(scrollX_ - 20);
        return;
    }
    if (drag_ == Drag::gain) {
        const Row& r = rowList[gainRow_];
        Uuid id = r.track->id;
        double db = clampd(gainOrig_ + (pos.x() - press_.x()) * 0.25, -60, 12);
        db = std::round(db * 2) / 2;
        doc_->relive([&](Project& p) {
            for (auto& t : p.audioTracks)
                if (t.id == id) t.gainDB = db;
        });
        return;
    }
    if (!dragMoved_) return;
    if (drag_ == Drag::marquee) {
        marquee_ = QRectF(press_, pos).normalized();
        std::vector<Uuid> ids;
        for (const Row& r : rowList) {
            if (r.kind == Row::caption) continue;
            for (const Clip& c : project.clips)
                if (c.trackID == r.track->id && clipRect(c, r).intersects(marquee_)) ids.push_back(c.id);
        }
        doc_->select(ids);
        update();
        return;
    }
    if (drag_ == Drag::move) {
        double dt = (pos.x() - press_.x()) / pps_;
        auto it = origStart_.find(primary_);
        if (it == origStart_.end()) return;
        double s = it->second, len = origEnd_[primary_] - it->second;
        std::vector<Uuid> ignore = doc_->selection;
        double snapStart = snapped(s + dt, ignore);
        double guideA = snapGuide_;
        double snapEnd = snapped(s + dt + len, ignore) - len;
        double guideB = snapGuide_;
        double pickStart = std::abs(snapStart - (s + dt)), pickEnd = std::abs(snapEnd - (s + dt));
        double newStart = s + dt;
        snapGuide_ = -1;
        if (guideA >= 0 && (guideB < 0 || pickStart <= pickEnd)) {
            newStart = snapStart;
            snapGuide_ = guideA;
        } else if (guideB >= 0) {
            newStart = snapEnd;
            snapGuide_ = guideB + 0;
            snapGuide_ = newStart + len;
        }
        newStart = std::max(0.0, project.snapFrame(newStart));
        double delta = newStart - s;
        // Lane under the pointer decides the destination track (same kind only).
        std::optional<Uuid> dest;
        for (const Row& r : rowList) {
            if (r.kind == Row::caption || pos.y() < r.y || pos.y() >= r.y + r.h) continue;
            int ci = project.indexOf(primary_);
            if (ci >= 0 && sameKind(r.track->kind, project.clips[ci].kind) && !r.track->locked) dest = r.track->id;
        }
        auto starts = origStart_;
        Uuid primary = primary_;
        auto ids = doc_->selection;
        doc_->relive([&](Project& p) {
            for (const Uuid& id : ids) {
                auto o = starts.find(id);
                if (o == starts.end()) continue;
                p.moveClip(id, std::max(0.0, o->second + delta), id == primary ? dest : std::nullopt);
            }
        });
        return;
    }
    if (drag_ == Drag::trimLeft || drag_ == Drag::trimRight) {
        bool left = drag_ == Drag::trimLeft;
        double t = snapped(timeAt(pos.x()), doc_->selection);
        t = project.snapFrame(t);
        double minDur = 0.5 / project.fps + 1e-6;
        // Clamp so every clip of the group stays valid and inside its source.
        double lo = -1e300, hi = 1e300;
        for (auto& [id, st] : origStart_) {
            int i = project.indexOf(id);
            if (i < 0) continue;
            // Compare to the pre-drag geometry, not the live one.
            double os = st, oe = origEnd_[id];
            const Clip& c = project.clips[i];
            const MediaAsset* asset = project.asset(c.assetID);
            if (left) {
                hi = std::min(hi, oe - minDur);
                lo = std::max(lo, 0.0);
                if (usesSource(c.kind) && !c.ramp) lo = std::max(lo, os - origSource_[id] / std::max(1e-6, c.speed));
            } else {
                lo = std::max(lo, os + minDur);
                if (usesSource(c.kind) && !c.ramp && asset && asset->duration > 0 && !c.isFreeze())
                    hi = std::min(hi, os + (asset->duration - origSource_[id]) / std::max(1e-6, c.speed));
            }
        }
        t = clampd(t, lo, std::max(lo, hi));
        auto starts = origStart_, ends = origEnd_;
        auto ids = doc_->selection;
        bool sticky = AppSettings::instance().sticky;
        Uuid primary = primary_;
        double delta = left ? 0 : t - trimOrigEdge_;
        doc_->relive([&](Project& p) {
            for (const Uuid& id : ids) {
                if (left) p.trimClip(id, t, std::nullopt);
                else p.trimClip(id, std::nullopt, t);
            }
            if (!left && sticky && std::abs(delta) > 1e-9) {
                // Clips glued to the tail follow the change in length.
                for (Clip& other : p.clips) {
                    if (std::find(ids.begin(), ids.end(), other.id) != ids.end()) continue;
                    for (const Uuid& id : ids) {
                        int i = p.indexOf(id);
                        if (i < 0) continue;
                        if (other.trackID == p.clips[i].trackID && other.start >= ends[id] - 1e-6) {
                            other.start = std::max(0.0, other.start + delta);
                            break;
                        }
                    }
                }
            }
            (void)starts;
            (void)primary;
        });
        return;
    }
}

void TimelineWidget::mouseReleaseEvent(QMouseEvent* e) {
    if (!doc_) return;
    if (e->button() == Qt::LeftButton) {
        if (drag_ == Drag::move || drag_ == Drag::trimLeft || drag_ == Drag::trimRight || drag_ == Drag::gain) {
            if (dragMoved_ || drag_ == Drag::gain) doc_->commitLive();
            else doc_->discardLive();
        }
        drag_ = Drag::none;
        snapGuide_ = -1;
        marquee_ = {};
        update();
    }
}

void TimelineWidget::mouseDoubleClickEvent(QMouseEvent* e) {
    if (!doc_ || e->button() != Qt::LeftButton) return;
    Hit hit = hitTest(e->position());
    auto rowList = rows();
    if (hit.kind == Hit::header) {
        const Row& r = rowList[hit.row];
        if (r.kind == Row::caption) return;
        Buttons b = buttons(r);
        if (b.db.contains(e->position()) && r.kind == Row::audio) emit gainTrackRequested(r.track->id);
        else emit renameTrackRequested(r.track->id);
        return;
    }
    if (hit.kind == Hit::clip) {
        emit clipActivated(hit.clipId);
        return;
    }
    if (hit.kind == Hit::lane && hit.row >= 0 && rowList[hit.row].kind != Row::caption) {
        // Double-click in a lane: nothing to edit there; place the playhead.
        doc_->seek(doc_->project().snapFrame(std::max(0.0, hit.time)));
        emit scrubbed(doc_->time());
    }
}

void TimelineWidget::wheelEvent(QWheelEvent* e) {
    if (!doc_) return;
    if (e->modifiers() & Qt::ControlModifier) {
        double anchor = timeAt(e->position().x());
        double factor = std::pow(1.0015, e->angleDelta().y());
        setPps(pps_ * factor, std::max(0.0, anchor));
        e->accept();
        return;
    }
    if (e->modifiers() & Qt::ShiftModifier || std::abs(e->angleDelta().x()) > std::abs(e->angleDelta().y())) {
        int d = e->angleDelta().x() != 0 ? e->angleDelta().x() : e->angleDelta().y();
        setScrollX(scrollX_ - d);
    } else if (contentHeight() > height() - rulerHeight) {
        setScrollY(scrollY_ - e->angleDelta().y() / 2);
    } else {
        setScrollX(scrollX_ - e->angleDelta().y());
    }
    e->accept();
}

void TimelineWidget::leaveEvent(QEvent*) {
    if (uiHover_.x() >= 0) {
        uiHover_ = QPointF(-1, -1);
        update();
    }
    if (hoverTime_ >= 0) {
        hoverTime_ = -1;
        emit skimRequested(-1);
        update();
    }
}

void TimelineWidget::dragEnterEvent(QDragEnterEvent* e) {
    const QMimeData* m = e->mimeData();
    if (m->hasFormat("application/x-editroom-assets") || m->hasFormat("application/x-editroom-new") || m->hasUrls()) e->acceptProposedAction();
}

void TimelineWidget::dragMoveEvent(QDragMoveEvent* e) {
    e->acceptProposedAction();
    double t = snapped(std::max(0.0, timeAt(e->position().x())), {});
    snapGuide_ = -1;
    dropTime_ = doc_ ? doc_->project().snapFrame(t) : t;
    update();
}

void TimelineWidget::dragLeaveEvent(QDragLeaveEvent*) {
    dropTime_ = -1;
    update();
}

void TimelineWidget::placeDropped(const QMimeData* mime, double time, int rowIndex) {
    auto rowList = rows();
    std::optional<Uuid> track;
    TrackKind want = TrackKind::video;
    if (rowIndex >= 0 && rowIndex < (int)rowList.size() && rowList[rowIndex].kind != Row::caption) {
        track = rowList[rowIndex].track->id;
        want = rowList[rowIndex].track->kind;
    }
    if (mime->hasFormat("application/x-editroom-new")) {
        QString what = QString::fromUtf8(mime->data("application/x-editroom-new"));
        std::optional<Uuid> vt = want == TrackKind::video ? track : std::nullopt;
        if (what == "text") ops::addText(*doc_, time, vt);
        else ops::addSolid(*doc_, time, vt);
        return;
    }
    std::vector<Uuid> ids;
    if (mime->hasFormat("application/x-editroom-assets")) {
        for (const QString& part : QString::fromUtf8(mime->data("application/x-editroom-assets")).split('\n', Qt::SkipEmptyParts))
            if (auto id = Uuid::parse(part.toStdString())) ids.push_back(*id);
    } else if (mime->hasUrls()) {
        QStringList paths;
        for (const QUrl& u : mime->urls())
            if (u.isLocalFile()) paths << u.toLocalFile();
        QString problem;
        ops::importFiles(*doc_, paths, &problem);
        for (const QString& path : paths)
            for (const MediaAsset& a : doc_->project().assets)
                if (QString::fromStdString(a.path) == QDir::toNativeSeparators(path)) ids.push_back(a.id);
    }
    if (ids.empty()) return;
    // An audio-only item dropped on a video lane (or the reverse) falls back to its own kind of track.
    const MediaAsset* first = doc_->project().asset(ids[0]);
    if (first && ((first->kind == MediaKind::audio) != (want == TrackKind::audio))) track.reset();
    ops::addAssets(*doc_, ids, time, track);
}

void TimelineWidget::dropEvent(QDropEvent* e) {
    if (!doc_) return;
    double t = snapped(std::max(0.0, timeAt(e->position().x())), {});
    snapGuide_ = -1;
    t = doc_->project().snapFrame(t);
    Hit hit = hitTest(e->position());
    dropTime_ = -1;
    placeDropped(e->mimeData(), t, hit.row);
    e->acceptProposedAction();
    update();
}

}  // namespace editroom
