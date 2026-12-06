#pragma once

#include <QObject>

namespace editroom {

// Application-wide event filter: gives every QMenu and combo-box list a "liquid glass" surface
// (blurred backdrop, translucent tint, rounded rim) with a fade-in, and blue capsule rows in combo lists.
class PopupStyler : public QObject {
public:
    explicit PopupStyler(QObject* parent = nullptr);
    bool eventFilter(QObject* o, QEvent* e) override;
};

}  // namespace editroom
