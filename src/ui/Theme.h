#pragma once

#include <QColor>
#include <QString>

namespace editroom {

struct Palette {
    QColor window, panel, panelAlt, field, border, text, dim, accent, hover, track, clipVideo, clipAudio, clipText, clipSolid;
};

const Palette& themePalette();
void applyTheme(const QString& name);   // Dark, Grey, Amber, Light, Auto
QString themeStyleSheet();
QColor magicButtonText();   // text and icon colour of the Magic and Export buttons (top right)
QColor exportButtonText();
QString formatTimecode(double seconds, double fps, bool smpte);
double parseTimecode(const QString& text, double fps, bool smpte, bool* ok = nullptr);

}  // namespace editroom
