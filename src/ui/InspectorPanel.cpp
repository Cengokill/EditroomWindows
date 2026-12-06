#include "ui/InspectorPanel.h"

#include "ui/AppSettings.h"
#include "ui/EditOps.h"
#include "ui/DisclosureHeader.h"
#include "ui/Icons.h"
#include "ui/Theme.h"

#include <QCheckBox>
#include <QPainterPath>
#include <QColorDialog>
#include <QComboBox>
#include <QConicalGradient>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFontComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadialGradient>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

namespace editroom {
namespace {

QSet<QString>& collapsedSections() {
    static QSet<QString> s{"Dynamic range"};
    return s;
}

QMap<QString, std::function<void(Clip&)>>& sectionClipboard() {
    static QMap<QString, std::function<void(Clip&)>> m;
    return m;
}

QColor toQ(const Rgba& c) { return QColor::fromRgbF(clampd(c.r, 0, 1), clampd(c.g, 0, 1), clampd(c.b, 0, 1)); }
Rgba fromQ(const QColor& c) { return Rgba{c.redF(), c.greenF(), c.blueF(), 1}; }

const QStringList kLooks = {"None", "Warm film", "Golden hour", "Film print", "Teal and orange", "Pastel", "Bleach bypass", "Mono", "Cool night", "Faded", "LUT file…"};

// Circular colour wheel: the puck offsets shadows, midtones or highlights toward a hue.
class ColorWheel : public QWidget {
public:
    std::function<void(double, double)> onChange;
    std::function<void()> onCommit;
    ColorWheel() { setFixedSize(84, 84); setCursor(Qt::CrossCursor); }
    void setPoint(double x, double y) {
        x_ = x;
        y_ = y;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRectF r(4, 4, width() - 8, height() - 8);
        QConicalGradient hue(r.center(), 0);
        for (int i = 0; i <= 12; ++i) hue.setColorAt(i / 12.0, QColor::fromHsvF(1.0 - i / 12.0 == 1.0 ? 0 : 1.0 - i / 12.0, 0.75, 0.75));
        p.setPen(Qt::NoPen);
        p.setBrush(hue);
        p.drawEllipse(r);
        QRadialGradient fade(r.center(), r.width() / 2);
        fade.setColorAt(0, QColor(40, 40, 40, 235));
        fade.setColorAt(1, QColor(40, 40, 40, 0));
        p.setBrush(fade);
        p.drawEllipse(r);
        p.setPen(QPen(QColor(255, 255, 255, 60), 1));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(r);
        QPointF puck(r.center().x() + x_ * r.width() / 2, r.center().y() - y_ * r.height() / 2);
        p.setPen(QPen(Qt::white, 1.5));
        p.setBrush(QColor(0, 0, 0, 120));
        p.drawEllipse(puck, 5, 5);
    }
    void mousePressEvent(QMouseEvent* e) override { move(e->position()); }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (e->buttons() & Qt::LeftButton) move(e->position());
    }
    void mouseReleaseEvent(QMouseEvent*) override {
        if (onCommit) onCommit();
    }
    void mouseDoubleClickEvent(QMouseEvent*) override {
        x_ = y_ = 0;
        if (onChange) onChange(0, 0);
        if (onCommit) onCommit();
        update();
    }

private:
    void move(const QPointF& pos) {
        double rx = (pos.x() - width() / 2.0) / ((width() - 8) / 2.0), ry = -(pos.y() - height() / 2.0) / ((height() - 8) / 2.0);
        double m = std::sqrt(rx * rx + ry * ry);
        if (m > 1) {
            rx /= m;
            ry /= m;
        }
        x_ = rx;
        y_ = ry;
        update();
        if (onChange) onChange(rx, ry);
    }
    double x_ = 0, y_ = 0;
};


// A colour well: a small rounded square (34 x 20) filled with the colour, like the Compositor Windows colour well.
QPushButton* makeColorWell() {
    auto* well = new QPushButton;
    well->setFixedSize(34, 20);
    well->setCursor(Qt::PointingHandCursor);
    return well;
}
void paintColorWell(QPushButton* well, const QColor& c) {
    well->setStyleSheet(QString("QPushButton{background:%1;border:1.5px solid %2;border-radius:4px;padding:0;min-width:0;min-height:0;}")
                            .arg(c.name(), themePalette().dim.name()));
}

}  // namespace

InspectorPanel::InspectorPanel(QWidget* parent) : QWidget(parent) {
    setFixedWidth(panelWidth);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    scroll_ = new QScrollArea;
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setFrameShape(QFrame::NoFrame);
    root->addWidget(scroll_);
    // Labels and section frames bake the palette colours when built: rebuild them when the theme changes.
    connect(&AppSettings::instance(), &AppSettings::changed, this, [this] {
        if (themePalette().panel != builtPanel_) rebuild();
    });
}

void InspectorPanel::setDoc(EditorDoc* doc) {
    if (doc_) doc_->disconnect(this);
    doc_ = doc;
    signature_.clear();
    if (doc_) {
        connect(doc_, &EditorDoc::selectionChanged, this, [this] { QTimer::singleShot(0, this, [this] { rebuild(); }); });
        connect(doc_, &EditorDoc::changed, this, [this] {
            if (signature() != signature_) QTimer::singleShot(0, this, [this] { rebuild(); });
            else refreshValues();
        });
    }
    rebuild();
}

bool InspectorPanel::matches(const Clip& c, Src s) const {
    if (s == Src::visual) return c.kind != ClipKind::audio;
    if (s == Src::audio) return c.kind == ClipKind::audio;
    return true;
}

const Clip* InspectorPanel::sourceClip(Src s) const {
    if (!doc_) return nullptr;
    for (const Uuid& id : doc_->selection) {
        int i = doc_->project().indexOf(id);
        if (i >= 0 && matches(doc_->project().clips[i], s)) return &doc_->project().clips[i];
    }
    return nullptr;
}

QString InspectorPanel::signature() const {
    if (!doc_) return "none";
    QString s;
    if (doc_->selection.empty()) return doc_->captionsSelected ? "captions" : "sequence";
    for (const Uuid& id : doc_->selection) {
        int i = doc_->project().indexOf(id);
        if (i < 0) continue;
        const Clip& c = doc_->project().clips[i];
        s += QString::fromStdString(id.str()) + QString("%1%2%3%4%5%6%7%8%9%10%11%12%13|")
                                                      .arg((int)c.kind).arg(c.grade.has_value()).arg(c.hueSaturation.has_value()).arg(c.levels.has_value())
                                                      .arg(c.mask.has_value()).arg(c.greenScreen.has_value()).arg(c.dropShadow.has_value()).arg(c.transform.has_value())
                                                      .arg(c.transitionIn.has_value()).arg(c.ramp.has_value()).arg(c.text.showsOutline()).arg(c.text.showsShadow())
                                                      .arg(c.transform && c.transform->zoom ? 1 : 0)
                       + QString("%1%2%3").arg(c.transform && c.transform->xMove ? 1 : 0).arg(c.transform && c.transform->yMove ? 1 : 0).arg(c.grade && c.grade->look && c.grade->look->rfind("lut:", 0) == 0);
    }
    return s;
}

void InspectorPanel::rebuild() {
    if (!doc_) return;
    signature_ = signature();
    builtPanel_ = themePalette().panel;
    // A section appearing (first rotation, an effect added...) rebuilds the panel: stay where the user had scrolled.
    QString selectionKey = doc_->selection.empty() ? (doc_->captionsSelected ? "captions" : "sequence") : QString();
    for (const Uuid& id : doc_->selection) selectionKey += QString::fromStdString(id.str()) + ",";
    const int keepScroll = selectionKey == lastSelectionKey_ ? scroll_->verticalScrollBar()->value() : 0;
    lastSelectionKey_ = selectionKey;
    refreshers_.clear();
    QWidget* old = scroll_->takeWidget();
    if (old) old->deleteLater();
    content_ = new QWidget;
    layout_ = new QVBoxLayout(content_);
    layout_->setContentsMargins(12, 10, 12, 12);
    layout_->setSpacing(8);
    building_ = true;
    if (doc_->selection.empty()) {
        if (doc_->captionsSelected) buildCaptions();
        else buildSequence();
    } else {
        buildClips();
    }
    layout_->addStretch();
    building_ = false;
    scroll_->setWidget(content_);
    refreshValues();
    if (keepScroll > 0) {
        // The new content is laid out on the next event-loop turn: restore the position then (and now, if it already fits).
        content_->resize(scroll_->viewport()->width(), content_->sizeHint().height());
        scroll_->verticalScrollBar()->setValue(keepScroll);
        QTimer::singleShot(0, this, [this, keepScroll] { scroll_->verticalScrollBar()->setValue(keepScroll); });
    }
}

void InspectorPanel::refreshValues() {
    refreshing_ = true;
    for (auto& r : refreshers_) r();
    refreshing_ = false;
}

void InspectorPanel::applyLive(Src src, const std::function<void(Clip&)>& fn) {
    if (!doc_ || refreshing_ || building_) return;
    auto ids = doc_->selection;
    doc_->relive([&](Project& p) {
        for (const Uuid& id : ids) {
            int i = p.indexOf(id);
            if (i >= 0 && matches(p.clips[i], src)) fn(p.clips[i]);
        }
    });
}

void InspectorPanel::applyEdit(Src src, const std::function<void(Clip&)>& fn) {
    if (!doc_ || refreshing_ || building_) return;
    doc_->commitLive();
    auto ids = doc_->selection;
    doc_->edit([&](Project& p) {
        for (const Uuid& id : ids) {
            int i = p.indexOf(id);
            if (i >= 0 && matches(p.clips[i], src)) fn(p.clips[i]);
        }
    });
}

QWidget* InspectorPanel::section(const QString& title, QWidget* body, const SectionMenu* menu, std::function<void(bool)> eye, bool eyeOn, bool startCollapsed) {
    auto* frame = new QFrame;
    frame->setObjectName("inspectorSection");
    {
        const QColor t = themePalette().text;
        frame->setStyleSheet(QString("QFrame#inspectorSection{background:rgba(%1,%2,%3,0.05);border:1px solid rgba(%1,%2,%3,0.10);border-radius:14px;}").arg(t.red()).arg(t.green()).arg(t.blue()));
    }
    auto* v = new QVBoxLayout(frame);
    v->setContentsMargins(10, 6, 10, 8);
    v->setSpacing(6);
    auto* head = new QHBoxLayout;
    head->setSpacing(4);
    bool collapsed = collapsedSections().contains(title) || (startCollapsed && !collapsedSections().contains("~" + title));
    auto* toggle = new DisclosureHeader(title);
    toggle->setOpen(!collapsed, false);
    head->addWidget(toggle, 1);
    if (eye) {
        auto* e = new QToolButton;
        e->setCheckable(true);
        e->setChecked(eyeOn);
        e->setObjectName("glassIcon");
        e->setIconSize(QSize(14, 14));
        e->setIcon(Icons::icon(eyeOn ? Glyph::Eye : Glyph::EyeSlash));
        e->setToolTip("Enable or disable without removing");
        e->setFixedSize(26, 26);
        connect(e, &QToolButton::toggled, this, [e, eye](bool on) {
            e->setIcon(Icons::icon(on ? Glyph::Eye : Glyph::EyeSlash));
            eye(on);
        });
        head->addWidget(e);
    }
    if (menu) {
        auto* m = new QToolButton;
        m->setObjectName("glassIcon");
        m->setIcon(Icons::icon(Glyph::Dots));
        m->setIconSize(QSize(16, 16));
        m->setFixedSize(26, 26);
        m->setPopupMode(QToolButton::InstantPopup);
        auto* qm = new QMenu(m);
        SectionMenu cfg = *menu;
        QString key = title;
        qm->addAction("Copy", this, [this, cfg, key] {
            if (const Clip* c = sourceClip(cfg.src)) {
                if (cfg.copy) sectionClipboard()[key] = cfg.copy(*c);
            }
        });
        qm->addAction("Paste", this, [this, cfg, key] {
            auto it = sectionClipboard().find(key);
            if (it == sectionClipboard().end()) return;
            auto paste = it.value();
            applyEdit(cfg.src, paste);
        });
        qm->addSeparator();
        if (cfg.reset) qm->addAction("Reset", this, [this, cfg] { applyEdit(cfg.src, cfg.reset); });
        if (cfg.remove) qm->addAction("Remove", this, [this, cfg] { applyEdit(cfg.src, cfg.remove); });
        m->setMenu(qm);
        head->addWidget(m);
    }
    v->addLayout(head);
    v->addWidget(body);  // parent first: showing a parentless body flashes it as a top-level window
    body->setVisible(!collapsed);
    connect(toggle, &QAbstractButton::clicked, this, [toggle, body, title, startCollapsed] {
        bool show = !toggle->isOpen();
        toggle->setOpen(show, true);
        DisclosureHeader::animateBody(body, show, true);
        if (show) {
            collapsedSections().remove(title);
            if (startCollapsed) collapsedSections().insert("~" + title);
        } else {
            collapsedSections().insert(title);
            collapsedSections().remove("~" + title);
        }
    });
    return frame;
}

QWidget* InspectorPanel::num(const Num& n) {
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(6);
    auto* label = new QLabel(n.label);
    label->setFixedWidth(84);
    label->setStyleSheet(QString("color:%1;").arg(themePalette().dim.name()));
    auto* slider = new QSlider(Qt::Horizontal);
    slider->setRange(0, 1000);
    auto* spin = new QDoubleSpinBox;
    spin->setRange(n.lo, n.hi);
    spin->setDecimals(n.decimals);
    spin->setSingleStep(n.step);
    spin->setSuffix(n.suffix);
    spin->setFixedWidth(82);
    spin->setKeyboardTracking(false);
    h->addWidget(label);
    h->addWidget(slider, 1);
    h->addWidget(spin);
    auto toSlider = [n](double ui) { return (int)std::lround((ui - n.lo) / std::max(1e-9, n.hi - n.lo) * 1000); };
    auto fromSlider = [n](int v) { return n.lo + v / 1000.0 * (n.hi - n.lo); };
    connect(slider, &QSlider::valueChanged, this, [=](int v) {
        if (refreshing_ || building_) return;
        double ui = fromSlider(v);
        QSignalBlocker b(spin);
        spin->setValue(ui);
        ui = spin->value();
        auto set = n.set;
        double scale = n.scale;
        if (slider->isSliderDown()) applyLive(n.src, [=](Clip& c) { set(c, ui / scale); });
        else applyEdit(n.src, [=](Clip& c) { set(c, ui / scale); });
    });
    connect(slider, &QSlider::sliderReleased, this, [this] {
        if (doc_) doc_->commitLive();
    });
    connect(spin, &QDoubleSpinBox::valueChanged, this, [=](double ui) {
        if (refreshing_ || building_) return;
        QSignalBlocker b(slider);
        slider->setValue(toSlider(ui));
        auto set = n.set;
        double scale = n.scale;
        applyEdit(n.src, [=](Clip& c) { set(c, ui / scale); });
    });
    refreshers_.push_back([=] {
        const Clip* c = sourceClip(n.src);
        if (!c || spin->hasFocus()) return;
        double ui = clampd(n.get(*c) * n.scale, n.lo, n.hi);
        QSignalBlocker b1(slider), b2(spin);
        spin->setValue(ui);
        slider->setValue(toSlider(ui));
    });
    return row;
}

QWidget* InspectorPanel::check(const QString& label, std::function<bool(const Clip&)> get, std::function<void(Clip&, bool)> set, Src src) {
    auto* box = new QCheckBox(label);
    connect(box, &QCheckBox::toggled, this, [=](bool on) {
        if (refreshing_ || building_) return;
        applyEdit(src, [=](Clip& c) { set(c, on); });
    });
    refreshers_.push_back([=] {
        if (const Clip* c = sourceClip(src)) {
            QSignalBlocker b(box);
            box->setChecked(get(*c));
        }
    });
    return box;
}

QWidget* InspectorPanel::combo(const QString& label, const QStringList& items, std::function<int(const Clip&)> get, std::function<void(Clip&, int)> set, Src src) {
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* l = new QLabel(label);
    l->setFixedWidth(84);
    l->setStyleSheet(QString("color:%1;").arg(themePalette().dim.name()));
    auto* box = new QComboBox;
    box->addItems(items);
    h->addWidget(l);
    h->addWidget(box, 1);
    connect(box, &QComboBox::activated, this, [=](int i) {
        if (refreshing_ || building_) return;
        applyEdit(src, [=](Clip& c) { set(c, i); });
    });
    refreshers_.push_back([=] {
        if (const Clip* c = sourceClip(src)) {
            QSignalBlocker b(box);
            box->setCurrentIndex(get(*c));
        }
    });
    return row;
}

QWidget* InspectorPanel::color(const QString& label, std::function<Rgba(const Clip&)> get, std::function<void(Clip&, Rgba)> set, Src src) {
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* l = new QLabel(label);
    l->setFixedWidth(84);
    l->setStyleSheet(QString("color:%1;").arg(themePalette().dim.name()));
    auto* button = makeColorWell();
    h->addWidget(l);
    h->addWidget(button);
    h->addStretch(1);
    auto paintSwatch = [button](const Rgba& c) { paintColorWell(button, toQ(c)); };
    connect(button, &QPushButton::clicked, this, [=] {
        const Clip* c = sourceClip(src);
        if (!c) return;
        QColor chosen = QColorDialog::getColor(toQ(get(*c)), this, label);
        if (!chosen.isValid()) return;
        Rgba rgba = fromQ(chosen);
        applyEdit(src, [=](Clip& cl) { set(cl, rgba); });
    });
    refreshers_.push_back([=] {
        if (const Clip* c = sourceClip(src)) paintSwatch(get(*c));
    });
    return row;
}

QWidget* InspectorPanel::wheel(const QString& label, std::function<WheelPoint(const Clip&)> get, std::function<void(Clip&, WheelPoint)> set, std::function<double(const Clip&)> levelGet,
                               std::function<void(Clip&, double)> levelSet) {
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(2);
    auto* l = new QLabel(label);
    l->setAlignment(Qt::AlignCenter);
    l->setStyleSheet(QString("color:%1;").arg(themePalette().dim.name()));
    auto* wheelW = new ColorWheel;
    auto* level = new QSlider(Qt::Horizontal);
    level->setRange(-100, 100);
    level->setToolTip(label + " level");
    v->addWidget(l);
    v->addWidget(wheelW, 0, Qt::AlignHCenter);
    v->addWidget(level);
    wheelW->onChange = [=](double x, double y) {
        if (refreshing_ || building_) return;
        applyLive(Src::visual, [=](Clip& c) { set(c, WheelPoint{x, y}); });
    };
    wheelW->onCommit = [this] {
        if (doc_) doc_->commitLive();
    };
    connect(level, &QSlider::valueChanged, this, [=](int v2) {
        if (refreshing_ || building_) return;
        if (level->isSliderDown()) applyLive(Src::visual, [=](Clip& c) { levelSet(c, v2); });
        else applyEdit(Src::visual, [=](Clip& c) { levelSet(c, v2); });
    });
    connect(level, &QSlider::sliderReleased, this, [this] {
        if (doc_) doc_->commitLive();
    });
    refreshers_.push_back([=] {
        if (const Clip* c = sourceClip(Src::visual)) {
            WheelPoint p = get(*c);
            wheelW->setPoint(p.x, p.y);
            QSignalBlocker b(level);
            level->setValue((int)std::lround(levelGet(*c)));
        }
    });
    return w;
}

namespace {

QWidget* column(std::initializer_list<QWidget*> widgets, int spacing = 6) {
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(spacing);
    for (QWidget* x : widgets) v->addWidget(x);
    return w;
}

ClipTransform& ensureTransform(Clip& c) {
    if (!c.transform) c.transform = ClipTransform{};
    return *c.transform;
}

ColorGrade& ensureGrade(Clip& c) {
    if (!c.grade) c.grade = ColorGrade{};
    return *c.grade;
}

}  // namespace

#include "ui/InspectorBuild.inc"
