#pragma once

#include "ui/EditorDoc.h"

#include <QColor>
#include <QMap>
#include <QWidget>

#include <functional>

class QVBoxLayout;
class QScrollArea;
class QLabel;

namespace editroom {

// Right-hand inspector (fixed 320 pt): sequence settings, caption style, or the sections of the selected clips.
class InspectorPanel : public QWidget {
    Q_OBJECT
public:
    static constexpr int panelWidth = 320;
    explicit InspectorPanel(QWidget* parent = nullptr);
    void setDoc(EditorDoc* doc);

signals:
    void infoRequested(const QString& title, const QString& text);

private:
    enum class Src { visual, audio, any };
    struct Num {
        QString label;
        double lo, hi, step;
        int decimals;
        QString suffix;
        double scale;  // shown = value * scale
        std::function<double(const Clip&)> get;
        std::function<void(Clip&, double)> set;
        Src src = Src::any;
    };
    struct SectionMenu {
        std::function<void(Clip&)> reset, remove;
        std::function<std::function<void(Clip&)>(const Clip&)> copy;
        Src src = Src::visual;
    };

    void rebuild();
    void refreshValues();
    QString signature() const;
    void buildSequence();
    void buildCaptions();
    void buildClips();
    const Clip* sourceClip(Src s) const;
    QWidget* section(const QString& title, QWidget* body, const SectionMenu* menu = nullptr, std::function<void(bool)> eye = {}, bool eyeOn = true, bool startCollapsed = false);
    QWidget* num(const Num& n);
    QWidget* check(const QString& label, std::function<bool(const Clip&)> get, std::function<void(Clip&, bool)> set, Src src = Src::any);
    QWidget* combo(const QString& label, const QStringList& items, std::function<int(const Clip&)> get, std::function<void(Clip&, int)> set, Src src = Src::any);
    QWidget* color(const QString& label, std::function<Rgba(const Clip&)> get, std::function<void(Clip&, Rgba)> set, Src src = Src::any);
    QWidget* wheel(const QString& label, std::function<WheelPoint(const Clip&)> get, std::function<void(Clip&, WheelPoint)> set, std::function<double(const Clip&)> levelGet, std::function<void(Clip&, double)> levelSet);
    QWidget* projNum(const QString& label, double lo, double hi, double step, int decimals, const QString& suffix, double scale, std::function<double(const Project&)> get,
                     std::function<void(Project&, double)> set);
    QWidget* projCheck(const QString& label, std::function<bool(const Project&)> get, std::function<void(Project&, bool)> set);
    QWidget* projColor(const QString& label, std::function<Rgba(const Project&)> get, std::function<void(Project&, Rgba)> set);
    void applyLive(Src src, const std::function<void(Clip&)>& fn);
    void applyEdit(Src src, const std::function<void(Clip&)>& fn);
    bool matches(const Clip& c, Src s) const;

    EditorDoc* doc_ = nullptr;
    QScrollArea* scroll_ = nullptr;
    QWidget* content_ = nullptr;
    QVBoxLayout* layout_ = nullptr;
    QString signature_;
    QColor builtPanel_;  // panel colour the sections were built with: a theme change rebuilds them
    QString lastSelectionKey_;  // which clips the panel was last built for: same clips = keep the scroll position
    std::vector<std::function<void()>> refreshers_;
    bool building_ = false;
    bool refreshing_ = false;
};

}  // namespace editroom
