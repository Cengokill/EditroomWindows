#pragma once

#include <QStringList>
#include <QWidget>

namespace editroom {

// Project tabs: name, unsaved dot, close cross on hover, context menu, "+" and an overflow button.
class TabStrip : public QWidget {
    Q_OBJECT
public:
    explicit TabStrip(QWidget* parent = nullptr);
    void setTabs(const QStringList& names, const QList<bool>& dirty, int current);
    int current() const { return current_; }
    QSize sizeHint() const override { return {400, 34}; }

signals:
    void currentChanged(int index);
    void closeRequested(int index);
    void closeOthersRequested(int index);
    void newRequested();

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;
    void resizeEvent(QResizeEvent*) override;

private:
    struct Slot {
        int index;
        QRectF rect, close;
    };
    void layoutSlots();
    int indexAt(const QPointF& p) const;
    QStringList names_;
    QList<bool> dirty_;
    int current_ = 0;
    int hover_ = -1;
    bool hoverClose_ = false;
    std::vector<Slot> slots_;
    QRectF plus_, more_;
    int hidden_ = 0;
    QList<int> hiddenIndexes_;
};

}  // namespace editroom
