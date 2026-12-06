#pragma once

#include <QAbstractButton>
#include <QPropertyAnimation>

namespace editroom {

// iOS-style disclosure header: a crisp vector chevron that rotates smoothly, hover feedback,
// and a helper that slides/fades a body widget open or closed.
class DisclosureHeader : public QAbstractButton {
    Q_OBJECT
    Q_PROPERTY(qreal progress READ progress WRITE setProgress)
public:
    explicit DisclosureHeader(const QString& title, QWidget* parent = nullptr);
    bool isOpen() const { return open_; }
    void setOpen(bool open, bool animated);
    qreal progress() const { return progress_; }
    void setProgress(qreal p);
    QSize sizeHint() const override;

    // Slides + fades `body` open/closed (maximumHeight + opacity). Without `animated` it just toggles.
    static void animateBody(QWidget* body, bool show, bool animated);

protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent*) override { hover_ = true; update(); }
    void leaveEvent(QEvent*) override { hover_ = false; update(); }

private:
    bool open_ = false, hover_ = false;
    qreal progress_ = 0;
    QPropertyAnimation* anim_ = nullptr;
};

}  // namespace editroom
