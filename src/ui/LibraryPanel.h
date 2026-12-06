#pragma once

#include "ui/EditorDoc.h"

#include <QMap>
#include <QWidget>

class QAction;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QHBoxLayout;

namespace editroom {

// Media library: breadcrumb header, Text / Solid / Import, search, thumbnails or list, context menu.
class LibraryPanel : public QWidget {
    Q_OBJECT
public:
    explicit LibraryPanel(const QMap<QString, QAction*>& actions, QWidget* parent = nullptr);
    void setDoc(EditorDoc* doc);
    void setDropHint(bool visible);
    std::vector<Uuid> selectedAssets() const;

signals:
    void skim(const Uuid& asset, double fraction);
    void skimEnded();

protected:
    bool eventFilter(QObject*, QEvent*) override;
    void resizeEvent(QResizeEvent*) override;

private:
    void rebuild();
    void showMenu(const QPoint& global);
    void addSelectedToTimeline();
    void openItem(QListWidgetItem*);
    void updateHeader();
    EditorDoc* doc_ = nullptr;
    QMap<QString, QAction*> actions_;
    QHBoxLayout* crumbs_ = nullptr;
    QLineEdit* search_ = nullptr;
    QListWidget* list_ = nullptr;
    QLabel* banner_ = nullptr;
    QLabel* hint_ = nullptr;
    QLabel* empty_ = nullptr;
    QString lastSkimItem_;
};

}  // namespace editroom
