#include "ui/Theme.h"

#include "ui/Icons.h"

#include <QApplication>
#include <QDir>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <QGuiApplication>
#include <QStyleHints>

#include <cmath>

namespace editroom {
namespace {

Palette dark() {
    return {QColor("#0A0A0A"), QColor("#121212"), QColor("#181818"), QColor("#1C1C1C"), QColor("#2C2C2C"), QColor("#F2F2F0"), QColor("#9A9A96"),
            QColor("#0A84FF"), QColor("#262626"), QColor("#0D0D0D"), QColor("#2F5D8A"), QColor("#2E7A5B"), QColor("#8A5FBF"), QColor("#8A6B2F")};
}
Palette grey() {
    return {QColor("#2A2A2C"), QColor("#323235"), QColor("#38383B"), QColor("#3E3E42"), QColor("#4A4A4F"), QColor("#ECECEA"), QColor("#A4A4A0"),
            QColor("#0A84FF"), QColor("#46464A"), QColor("#2E2E31"), QColor("#4A78A8"), QColor("#468F70"), QColor("#9F78CF"), QColor("#A08440")};
}
Palette amber() {
    return {QColor("#120D06"), QColor("#1A130A"), QColor("#21180C"), QColor("#271C0E"), QColor("#3A2A14"), QColor("#F6E7CC"), QColor("#B49A70"),
            QColor("#F2A21E"), QColor("#33250F"), QColor("#150F07"), QColor("#8C6A2B"), QColor("#6F8A3A"), QColor("#A06A9A"), QColor("#B5762A")};
}
Palette light() {
    return {QColor("#ECECEA"), QColor("#F6F6F4"), QColor("#FFFFFF"), QColor("#FFFFFF"), QColor("#CFCFCB"), QColor("#1B1B1A"), QColor("#6A6A66"),
            QColor("#007AFF"), QColor("#E2E2DE"), QColor("#E4E4E0"), QColor("#7FA8D6"), QColor("#7FC4A4"), QColor("#B99AE0"), QColor("#D9B873")};
}

Palette g_palette = dark();

}  // namespace

const Palette& themePalette() { return g_palette; }

namespace {
QString g_chevDown, g_chevUp;

// Renders a crisp chevron (1x and @2x/@3x files) for stylesheet `image:` rules.
QString renderChevron(const QString& tag, double rotation, const QColor& color) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/editroom-ui";
    QDir().mkpath(dir);
    QString base = QString("%1/%2-%3").arg(dir, tag, color.name().mid(1));
    for (int scale : {1, 2, 3}) {
        int px = 12 * scale;
        QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.translate(px / 2.0, px / 2.0);
        p.rotate(rotation);
        Icons::paint(p, Glyph::Chevron, QRectF(-px / 2.0, -px / 2.0, px, px), color);
        p.end();
        img.save(scale == 1 ? base + ".png" : QString("%1@%2x.png").arg(base).arg(scale));
    }
    return base + ".png";
}

// Check box indicator for the stylesheet `image:` rules: a field-coloured rounded square, filled with the accent and
// ticked in white when checked (same drawing as the Compositor Windows check box). 1x, @2x and @3x files.
QString g_cb[5];  // off, off hovered, on, off disabled, on disabled
QString renderCheckBox(bool checked, bool hovered, bool enabled, const Palette& pal) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/editroom-ui";
    QDir().mkpath(dir);
    // Every colour the drawing uses is part of the name: a path is also the key of Qt's pixmap cache.
    const QString colours = pal.accent.name().mid(1) + pal.field.name().mid(1) + pal.border.name().mid(1) + pal.dim.name().mid(1) + pal.panel.name().mid(1);
    const QString base = QString("%1/cb-%2-%3%4%5").arg(dir, colours).arg(checked).arg(hovered).arg(enabled);
    for (int scale : {1, 2, 3}) {
        const int px = 16 * scale;
        QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.scale(scale, scale);
        const QRectF box = QRectF(0, 0, 16, 16).adjusted(.5, .5, -.5, -.5);
        if (checked) {
            p.setPen(Qt::NoPen);
            p.setBrush(enabled ? pal.accent : pal.border);
            p.drawRoundedRect(box, 4, 4);
            QPainterPath mark;
            mark.moveTo(box.left() + box.width() * .26, box.top() + box.height() * .54);
            mark.lineTo(box.left() + box.width() * .43, box.top() + box.height() * .70);
            mark.lineTo(box.left() + box.width() * .75, box.top() + box.height() * .30);
            p.setPen(QPen(enabled ? QColor(Qt::white) : pal.dim, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(mark);
        } else {
            p.setPen(QPen(hovered && enabled ? pal.dim : pal.border, 1));
            p.setBrush(enabled ? pal.field : pal.panel);
            p.drawRoundedRect(box, 4, 4);
        }
        p.end();
        img.save(scale == 1 ? base + ".png" : QString("%1@%2x.png").arg(base).arg(scale));
    }
    return base + ".png";
}
}  // namespace

void applyTheme(const QString& name) {
    QString n = name;
    if (n == "Auto") n = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light ? "Light" : "Dark";
    if (n == "Grey") g_palette = grey();
    else if (n == "Amber") g_palette = amber();
    else if (n == "Light") g_palette = light();
    else g_palette = dark();
    g_chevDown = renderChevron("chev-down", 90, g_palette.dim);
    g_chevUp = renderChevron("chev-up", -90, g_palette.dim);
    g_cb[0] = renderCheckBox(false, false, true, g_palette);
    g_cb[1] = renderCheckBox(false, true, true, g_palette);
    g_cb[2] = renderCheckBox(true, false, true, g_palette);
    g_cb[3] = renderCheckBox(false, false, false, g_palette);
    g_cb[4] = renderCheckBox(true, false, false, g_palette);
    qApp->setStyleSheet(themeStyleSheet());
}

QColor magicButtonText() { return themeIsLight() ? QColor("#1C1C1E") : QColor("#F5F5F7"); }
QColor exportButtonText() { return themeIsLight() ? QColor("#F5F5F7") : QColor("#1C1C1E"); }

QString themeStyleSheet() {
    const Palette& p = g_palette;
    auto c = [](const QColor& col) { return col.name(); };
    auto rgba = [](const QColor& col, double a) {
        return QString("rgba(%1,%2,%3,%4)").arg(col.red()).arg(col.green()).arg(col.blue()).arg(a);
    };
    const SystemColors& sys = systemColors();
    const bool light = themeIsLight();
    return QString(R"(
* { font-family: "Segoe UI", sans-serif; font-size: 12px; }
QMainWindow, QDialog, QWidget#root { background: %1; color: %6; }
QWidget { color: %6; }
QToolTip { background: %4; color: %6; border: 1px solid %5; padding: 3px 6px; }
QMenuBar { background: %2; color: %6; border-bottom: 1px solid %5; }
QMenuBar::item { padding: 4px 10px; background: transparent; }
QMenuBar::item:selected { background: %9; }
QMenu { background: transparent; color: %6; border: 0; padding: 7px; }
QMenu::item { padding: 7px 26px 7px 14px; border-radius: 15px; margin: 1px 0; }
QMenu::item:selected { background: %8; color: white; }
QMenu::item:disabled { color: %7; background: transparent; }
QMenu::separator { height: 1px; background: @SEP@; margin: 5px 12px; }
QMenu::indicator { width: 14px; height: 14px; left: 6px; }
QComboBoxPrivateContainer { background: transparent; border: none; }
QPushButton, QToolButton { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 %10, stop:1 %4); color: %6; border: 1px solid %11; border-radius: 9px; padding: 4px 12px; font-weight: 500; }
QPushButton:hover, QToolButton:hover { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 %12, stop:1 %9); }
QPushButton:pressed, QToolButton:pressed { background: %13; border-color: %5; }
QPushButton:disabled, QToolButton:disabled { color: %7; background: %3; border-color: %11; }
QPushButton, QToolButton, QCheckBox, QRadioButton { outline: none; }
QPushButton { min-width: 64px; min-height: 22px; }
QPushButton:focus, QToolButton:focus { border: 1px solid %8; }
QPushButton:checked, QToolButton:checked { background: %14; border: 1px solid %8; color: %8; }
QPushButton:checked:hover, QToolButton:checked:hover { background: %15; }
QPushButton:default { background: @PBG@; border: 1px solid @PBD@; color: @PFG@; font-weight: 600; padding: 4px 14px; border-radius: 15px; }
QPushButton:default:hover { background: @PBGH@; }
QPushButton:default:pressed { background: @PBGP@; }
QPushButton#primary { background: @EBG@; border: 1px solid @EBD@; color: @EFG@; font-weight: 600; padding: 4px 14px; border-radius: 15px; }
QPushButton#primary:hover { background: @EBGH@; }
QPushButton#primary:pressed { background: @EBGP@; }
QPushButton#primary:disabled { background: %3; border-color: %5; color: %7; }
QPushButton#magic { background: @MBG@; border: 1px solid @MBD@; color: @MFG@; font-weight: 600; padding: 4px 14px; border-radius: 15px; }
QPushButton#magic:hover { background: @MBGH@; }
QPushButton#magic:pressed { background: @MBGP@; }
QPushButton#magic:disabled { background: %3; border-color: %5; color: %7; }
QToolButton#glassIcon { background: @GI@; border: 1px solid @GIB@; border-radius: 14px; padding: 0; }
QToolButton#glassIcon:hover { background: @GIH@; }
QToolButton#glassIcon:pressed { background: @GIP@; padding: 0; }
QToolButton#glassIcon::menu-indicator { image: none; }
QToolButton#transport { background: transparent; border: none; border-radius: 17px; padding: 0; }
QToolButton#transport:hover { background: %9; }
QToolButton#transport:pressed { background: %13; padding: 0; }
QToolButton#transport:disabled { background: transparent; }
QToolButton#transport:checked { background: %14; color: %8; }
QToolButton#transportPlay { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 %16, stop:1 %8); border: 1px solid %17; border-radius: 20px; padding: 0; }
QToolButton#transportPlay:hover { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 %18, stop:1 %16); }
QToolButton#transportPlay:pressed { background: %17; padding: 0; }
QToolButton { padding: 3px 9px; }
QToolButton::menu-indicator { image: none; }
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit, QKeySequenceEdit { background: %4; color: %6; border: 1px solid %5; border-radius: 4px; padding: 3px 6px; selection-background-color: %8; selection-color: white; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus { border-color: %8; }
QComboBox { padding-right: 24px; border-radius: 9px; }
QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: center right; border: none; width: 24px; }
QComboBox::down-arrow { image: url(@CHEV_DOWN@); width: 12px; height: 12px; }
QComboBox QAbstractItemView { background: transparent; color: %6; border: 0; padding: 6px; outline: 0; }
QComboBox QAbstractItemView::item { min-height: 28px; padding: 3px 8px; background: transparent; }
QComboBox QAbstractItemView::item:selected, QComboBox QAbstractItemView::item:hover { background: transparent; }
QAbstractSpinBox { padding-right: 18px; border-radius: 8px; }
QAbstractSpinBox::up-button { subcontrol-origin: border; subcontrol-position: top right; width: 16px; border: none; background: transparent; }
QAbstractSpinBox::down-button { subcontrol-origin: border; subcontrol-position: bottom right; width: 16px; border: none; background: transparent; }
QAbstractSpinBox::up-arrow { image: url(@CHEV_UP@); width: 8px; height: 8px; }
QAbstractSpinBox::down-arrow { image: url(@CHEV_DOWN@); width: 8px; height: 8px; }
QListWidget, QTreeWidget, QListView, QScrollArea { background: %2; border: none; outline: 0; }
QScrollArea > QWidget, QScrollArea > QWidget > QWidget { background: transparent; }
QListWidget::item { padding: 3px; border-radius: 4px; }
QListWidget::item:selected { background: %9; border: 1px solid %8; color: %6; }
QListWidget::item:hover { background: %9; }
QCheckBox, QRadioButton, QLabel { background: transparent; }
QCheckBox { spacing: 7px; }
QCheckBox::indicator { width: 16px; height: 16px; image: url(@CB_OFF@); }
QCheckBox::indicator:hover { image: url(@CB_OFF_H@); }
QCheckBox::indicator:checked { image: url(@CB_ON@); }
QCheckBox::indicator:disabled { image: url(@CB_OFF_D@); }
QCheckBox::indicator:checked:disabled { image: url(@CB_ON_D@); }
QSlider::groove:horizontal { height: 4px; background: %5; border-radius: 2px; }
QSlider::handle:horizontal { background: %6; width: 12px; height: 12px; margin: -4px 0; border-radius: 6px; }
QSlider::sub-page:horizontal { background: %8; border-radius: 2px; }
QSlider::groove:vertical { width: 4px; background: %5; border-radius: 2px; }
QSlider::handle:vertical { background: %6; height: 12px; width: 12px; margin: 0 -4px; border-radius: 6px; }
QScrollBar:horizontal { background: %1; height: 12px; margin: 0; }
QScrollBar:vertical { background: %1; width: 12px; margin: 0; }
QScrollBar::handle { background: %5; border-radius: 5px; min-width: 24px; min-height: 24px; }
QScrollBar::handle:hover { background: %7; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QSplitter::handle { background: %5; }
QSplitter::handle:horizontal { width: 1px; }
QSplitter::handle:vertical { height: 1px; }
QTabWidget::pane { border: 1px solid %5; border-radius: 4px; top: -1px; }
QTabBar::tab { background: %3; color: %7; padding: 6px 16px; border: 1px solid %5; border-bottom: none; border-top-left-radius: 5px; border-top-right-radius: 5px; margin-right: 2px; }
QTabBar::tab:selected { background: %4; color: %6; }
QGroupBox { border: 1px solid %5; border-radius: 6px; margin-top: 10px; padding-top: 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 8px; color: %7; }
QProgressBar { background: %4; border: 1px solid %5; border-radius: 4px; text-align: center; height: 14px; }
QProgressBar::chunk { background: %8; border-radius: 3px; }
QHeaderView::section { background: %3; color: %7; border: none; padding: 4px; }
QTableWidget { background: %2; gridline-color: %5; border: 1px solid %5; }
QStatusBar { background: %2; color: %7; border-top: 1px solid %5; }
)")
        .arg(c(p.window), c(p.panel), c(p.panelAlt), c(p.field), c(p.border), c(p.text), c(p.dim), c(p.accent), c(p.hover))
        .arg(c(p.field.lighter(118)), rgba(p.border, 0.75), c(p.hover.lighter(118)), c(p.border.darker(110)),
             rgba(p.accent, 0.22), rgba(p.accent, 0.32), c(p.accent.lighter(125)), c(p.accent.darker(130)),
             c(p.accent.lighter(140)))
        .arg(c(sys.purple.lighter(115)), c(sys.purple.darker(105)))
        .replace("@SEP@", rgba(p.text, 0.14))
        .replace("@PBG@", rgba(p.accent, 0.26)).replace("@PBD@", rgba(p.accent, 0.55))
        .replace("@PBGH@", rgba(p.accent, 0.36)).replace("@PBGP@", rgba(p.accent, 0.46))
        .replace("@PFG@", c(light ? p.accent.darker(125) : p.accent.lighter(150)))
        // Top-right buttons, as on the Mac: Magic is a neutral grey pill, Export the inverse (light on a dark theme, dark on a light one).
        .replace("@MBG@", rgba(light ? QColor(0, 0, 0) : QColor(255, 255, 255), light ? 0.08 : 0.13))
        .replace("@MBD@", rgba(light ? QColor(0, 0, 0) : QColor(255, 255, 255), light ? 0.14 : 0.10))
        .replace("@MBGH@", rgba(light ? QColor(0, 0, 0) : QColor(255, 255, 255), light ? 0.11 : 0.20))
        .replace("@MBGP@", rgba(light ? QColor(0, 0, 0) : QColor(255, 255, 255), light ? 0.16 : 0.27))
        .replace("@MFG@", c(magicButtonText()))
        .replace("@EBG@", light ? "#1C1C1E" : "#F2F2F4").replace("@EBD@", light ? "#000000" : "#FFFFFF")
        .replace("@EBGH@", light ? "#3A3A3C" : "#FFFFFF").replace("@EBGP@", light ? "#000000" : "#D4D4D8")
        .replace("@EFG@", c(exportButtonText()))
        .replace("@GI@", rgba(p.text, 0.08)).replace("@GIB@", rgba(p.text, 0.10))
        .replace("@GIH@", rgba(p.text, 0.15)).replace("@GIP@", rgba(p.text, 0.22))
        .replace("@CHEV_DOWN@", g_chevDown.replace('\\', '/'))
        .replace("@CHEV_UP@", g_chevUp.replace('\\', '/'))
        .replace("@CB_OFF@", g_cb[0].replace('\\', '/')).replace("@CB_OFF_H@", g_cb[1].replace('\\', '/'))
        .replace("@CB_ON@", g_cb[2].replace('\\', '/')).replace("@CB_OFF_D@", g_cb[3].replace('\\', '/'))
        .replace("@CB_ON_D@", g_cb[4].replace('\\', '/'));
}

QString formatTimecode(double seconds, double fps, bool smpte) {
    if (seconds < 0) seconds = 0;
    if (!smpte) {
        int m = (int)(seconds / 60);
        double s = seconds - m * 60;
        return QString("%1:%2").arg(m).arg(s, 5, 'f', 2, QChar('0'));
    }
    int nominal = std::max(1, (int)std::lround(fps));
    long long total = (long long)std::floor(seconds * fps + 1e-6);
    int f = (int)(total % nominal);
    long long secs = total / nominal;
    return QString("%1:%2:%3:%4").arg((int)(secs / 3600), 2, 10, QChar('0')).arg((int)(secs / 60 % 60), 2, 10, QChar('0')).arg((int)(secs % 60), 2, 10, QChar('0')).arg(f, 2, 10, QChar('0'));
}

double parseTimecode(const QString& text, double fps, bool smpte, bool* okOut) {
    bool ok = true;
    QStringList parts = text.trimmed().split(':');
    double value = 0;
    if (smpte) {
        // Parts are h:m:s:f from the right; a bare number is a frame count.
        double mult[4] = {1.0 / fps, 1, 60, 3600};
        int k = 0;
        for (int i = parts.size() - 1; i >= 0 && k < 4; --i, ++k) {
            bool n = false;
            double v = parts[i].toDouble(&n);
            if (!n) ok = false;
            value += v * mult[k];
        }
    } else {
        double mult[3] = {1, 60, 3600};
        int k = 0;
        for (int i = parts.size() - 1; i >= 0 && k < 3; --i, ++k) {
            bool n = false;
            double v = parts[i].toDouble(&n);
            if (!n) ok = false;
            value += v * mult[k];
        }
    }
    if (okOut) *okOut = ok;
    return ok ? value : 0;
}

}  // namespace editroom
