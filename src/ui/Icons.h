#pragma once

#include <QColor>
#include <QIcon>
#include <QPainter>
#include <QRectF>

namespace editroom {

// SF-Symbols-style vector glyphs, drawn on a 24x24 grid with a uniform stroke.
enum class Glyph {
    PrevEdit, PrevFrame, Play, Pause, NextFrame, NextEdit, Loop, Fullscreen,
    Magic, Export, Select, Blade, Split, Trash, Lock, Unlock, Eye, EyeSlash,
    Speaker, Mute, Headphones, Dots, Plus, Close, Snap, Filmstrip, Sticky,
    Skim, AudioScrub, ZoomFit, Chevron
};

// iOS system colors (dark / light variants chosen from the active theme).
struct SystemColors {
    QColor blue, green, red, orange, yellow, purple, gray, indigo;
};
const SystemColors& systemColors();
bool themeIsLight();

namespace Icons {

// Paints one glyph into `target`.
void paint(QPainter& p, Glyph g, const QRectF& target, const QColor& color);

// Theme-aware icon. `fixed` (if valid) overrides the normal color (e.g. white on a blue button).
// Checked state draws in system blue; disabled draws dimmed.
QIcon icon(Glyph g, const QColor& fixed = QColor());

}  // namespace Icons
}  // namespace editroom
