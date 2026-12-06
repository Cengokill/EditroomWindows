#include "ui/LibraryPanel.h"

#include "ui/AppSettings.h"
#include "ui/EditOps.h"
#include "ui/MediaServices.h"
#include "ui/Theme.h"

#include <QAction>
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDrag>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace editroom {
namespace {

constexpr int kIdRole = Qt::UserRole + 1;
constexpr int kTypeRole = Qt::UserRole + 2;  // "asset" or "folder"

class LibraryList : public QListWidget {
public:
    using QListWidget::QListWidget;

protected:
    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
        auto* mime = new QMimeData;
        QStringList ids;
        for (auto* it : items)
            if (it->data(kTypeRole).toString() == "asset") ids << it->data(kIdRole).toString();
        mime->setData("application/x-editroom-assets", ids.join('\n').toUtf8());
        return mime;
    }
};

// Click inserts at the playhead; drag drops onto the timeline.
class DragButton : public QToolButton {
public:
    DragButton(const QString& text, const QString& kind) : kind_(kind) {
        setText(text);
        setFixedHeight(24);
    }

protected:
    void mousePressEvent(QMouseEvent* e) override {
        start_ = e->position().toPoint();
        QToolButton::mousePressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if ((e->buttons() & Qt::LeftButton) && (e->position().toPoint() - start_).manhattanLength() > QApplication::startDragDistance()) {
            auto* drag = new QDrag(this);
            auto* mime = new QMimeData;
            mime->setData("application/x-editroom-new", kind_.toUtf8());
            drag->setMimeData(mime);
            setDown(false);
            drag->exec(Qt::CopyAction);
            return;
        }
        QToolButton::mouseMoveEvent(e);
    }

private:
    QString kind_;
    QPoint start_;
};

QString duration(double s) {
    int total = (int)s;
    return QString("%1:%2").arg(total / 60).arg(total % 60, 2, 10, QChar('0'));
}

QIcon placeholder(const MediaAsset& a, const QSize& size, bool missing) {
    QPixmap pm(size);
    pm.fill(missing ? QColor("#3A1C1C") : themePalette().panelAlt);
    QPainter p(&pm);
    p.setPen(missing ? QColor("#E5484D") : themePalette().dim);
    p.setFont(QFont("Segoe UI", size.height() / 4));
    p.drawText(pm.rect(), Qt::AlignCenter, missing ? "Missing" : a.kind == MediaKind::audio ? "♪" : "…");
    return QIcon(pm);
}

}  // namespace

LibraryPanel::LibraryPanel(const QMap<QString, QAction*>& actions, QWidget* parent) : QWidget(parent), actions_(actions) {
    setAcceptDrops(false);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 8);
    root->setSpacing(6);
    auto* head = new QHBoxLayout;
    head->setSpacing(4);
    crumbs_ = new QHBoxLayout;
    crumbs_->setSpacing(2);
    head->addLayout(crumbs_, 1);
    auto* text = new DragButton("Text", "text");
    text->setToolTip("Add a text clip at the playhead — or drag it onto the timeline");
    auto* solid = new DragButton("Solid", "solid");
    solid->setToolTip("Add a solid colour at the playhead — or drag it onto the timeline");
    auto* import = new QToolButton;
    import->setText("Import");
    import->setFixedHeight(24);
    import->setToolTip("Import media (Ctrl+I)");
    head->addWidget(text);
    head->addWidget(solid);
    head->addWidget(import);
    root->addLayout(head);
    connect(text, &QToolButton::clicked, this, [this] {
        if (QAction* a = actions_.value("edit.addText")) a->trigger();
    });
    connect(solid, &QToolButton::clicked, this, [this] {
        if (QAction* a = actions_.value("edit.addSolid")) a->trigger();
    });
    connect(import, &QToolButton::clicked, this, [this] {
        if (QAction* a = actions_.value("file.import")) a->trigger();
    });

    search_ = new QLineEdit;
    search_->setPlaceholderText("Search name, tags, “transcript word”");
    search_->setClearButtonEnabled(true);
    root->addWidget(search_);
    banner_ = new QLabel;
    banner_->setWordWrap(true);
    banner_->setStyleSheet("background:#3A2A14;color:#F2B33D;border-radius:4px;padding:5px;");
    banner_->hide();
    root->addWidget(banner_);
    list_ = new LibraryList;
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->setDragEnabled(true);
    list_->setDefaultDropAction(Qt::CopyAction);
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    list_->setMouseTracking(true);
    list_->viewport()->setMouseTracking(true);
    list_->viewport()->installEventFilter(this);
    list_->setResizeMode(QListView::Adjust);
    list_->setMovement(QListView::Static);
    list_->setWordWrap(true);
    root->addWidget(list_, 1);
    empty_ = new QLabel("No media yet.\nImport files, or drop them anywhere in the window.");
    empty_->setAlignment(Qt::AlignCenter);
    empty_->setWordWrap(true);
    empty_->setStyleSheet("color:#8A8A86;");
    root->addWidget(empty_);
    hint_ = new QLabel("Add to Media", this);
    hint_->setAlignment(Qt::AlignCenter);
    hint_->setStyleSheet("background:rgba(255,74,28,0.85);color:white;font-size:15px;font-weight:600;border:2px dashed white;border-radius:8px;");
    hint_->hide();

    connect(search_, &QLineEdit::textChanged, this, [this] { rebuild(); });
    connect(list_, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) { showMenu(list_->viewport()->mapToGlobal(pos)); });
    connect(list_, &QListWidget::itemDoubleClicked, this, &LibraryPanel::openItem);
    connect(list_, &QListWidget::itemSelectionChanged, this, [this] {
        if (!doc_) return;
        doc_->selectedAssets = selectedAssets();
        doc_->selectedAsset = doc_->selectedAssets.empty() ? std::nullopt : std::optional<Uuid>(doc_->selectedAssets.front());
    });
    connect(&AppSettings::instance(), &AppSettings::changed, this, [this] { rebuild(); });
    connect(&MediaServices::get(), &MediaServices::assetReady, this, [this] { rebuild(); });
}

void LibraryPanel::setDoc(EditorDoc* doc) {
    if (doc_) doc_->disconnect(this);
    doc_ = doc;
    if (doc_) connect(doc_, &EditorDoc::changed, this, &LibraryPanel::rebuild);
    rebuild();
}

void LibraryPanel::setDropHint(bool visible) {
    hint_->setGeometry(rect().adjusted(6, 6, -6, -6));
    hint_->setVisible(visible);
    hint_->raise();
}

void LibraryPanel::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    hint_->setGeometry(rect().adjusted(6, 6, -6, -6));
}

std::vector<Uuid> LibraryPanel::selectedAssets() const {
    std::vector<Uuid> ids;
    for (auto* it : list_->selectedItems())
        if (it->data(kTypeRole).toString() == "asset")
            if (auto id = Uuid::parse(it->data(kIdRole).toString().toStdString())) ids.push_back(*id);
    return ids;
}

void LibraryPanel::updateHeader() {
    while (crumbs_->count()) {
        auto* item = crumbs_->takeAt(0);
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    auto crumb = [&](const QString& text, bool link, std::function<void()> action) {
        auto* b = new QPushButton(text);
        b->setFlat(true);
        b->setCursor(link ? Qt::PointingHandCursor : Qt::ArrowCursor);
        b->setStyleSheet(QString("QPushButton{border:none;background:transparent;font-weight:700;letter-spacing:1px;color:%1;padding:2px 3px;}").arg(link ? themePalette().dim.name() : themePalette().text.name()));
        if (link) connect(b, &QPushButton::clicked, this, action);
        crumbs_->addWidget(b);
    };
    if (!doc_ || !doc_->libraryFolder) {
        crumb("MEDIA", false, {});
    } else {
        crumb("MEDIA", true, [this] {
            doc_->libraryFolder.reset();
            rebuild();
        });
        QString name = "Folder";
        if (doc_->project().folders)
            for (auto& f : *doc_->project().folders)
                if (f.id == *doc_->libraryFolder) name = QString::fromStdString(f.name).toUpper();
        crumb("›", false, {});
        crumb(name, false, {});
    }
    crumbs_->addStretch();
}

void LibraryPanel::rebuild() {
    if (!doc_) return;
    const Project& project = doc_->project();
    bool thumbs = AppSettings::instance().thumbnails;
    updateHeader();
    auto selected = selectedAssets();
    list_->blockSignals(true);
    list_->clear();
    QSize icon = thumbs ? QSize(112, 64) : QSize(40, 24);
    list_->setViewMode(thumbs ? QListView::IconMode : QListView::ListMode);
    list_->setIconSize(icon);
    list_->setGridSize(thumbs ? QSize(128, 108) : QSize());
    list_->setSpacing(thumbs ? 4 : 1);

    QString query = search_->text().trimmed();
    bool phrase = query.size() > 2 && query.startsWith('"') && query.endsWith('"');
    QString needle = phrase ? query.mid(1, query.size() - 2).toLower() : query.toLower();
    auto matches = [&](const MediaAsset& a) {
        if (needle.isEmpty()) return true;
        if (!phrase && QString::fromStdString(a.name).toLower().contains(needle)) return true;
        if (project.captionFixes)
            for (auto& [id, fixes] : *project.captionFixes)
                if (id == a.id)
                    for (auto& f : fixes)
                        if (QString::fromStdString(f.text).toLower().contains(needle)) return true;
        return false;
    };
    auto inFolder = [&](const MediaAsset& a, const MediaFolder& f) { return a.path.rfind(f.path, 0) == 0; };
    auto hidden = [&](const MediaAsset& a) {
        if (!project.hiddenMedia) return false;
        return std::find(project.hiddenMedia->begin(), project.hiddenMedia->end(), a.path) != project.hiddenMedia->end();
    };
    int shown = 0;
    QStringList missingFolders;
    if (project.folders && !doc_->libraryFolder) {
        for (const MediaFolder& f : *project.folders) {
            bool exists = QFileInfo::exists(QString::fromStdString(f.path));
            if (!exists) missingFolders << QString::fromStdString(f.name);
            if (!needle.isEmpty() && !QString::fromStdString(f.name).toLower().contains(needle)) continue;
            auto* item = new QListWidgetItem(QString::fromStdString(f.name));
            QPixmap pm(icon);
            pm.fill(themePalette().panelAlt);
            QPainter p(&pm);
            p.setPen(exists ? themePalette().text : QColor("#E5484D"));
            p.setFont(QFont("Segoe UI", icon.height() / 3));
            p.drawText(pm.rect(), Qt::AlignCenter, "📁");
            item->setIcon(QIcon(pm));
            item->setData(kIdRole, QString::fromStdString(f.id.str()));
            item->setData(kTypeRole, "folder");
            item->setFlags(item->flags() & ~Qt::ItemIsDragEnabled);
            list_->addItem(item);
            ++shown;
        }
    }
    const MediaFolder* current = nullptr;
    if (doc_->libraryFolder && project.folders)
        for (auto& f : *project.folders)
            if (f.id == *doc_->libraryFolder) current = &f;
    if (current && !QFileInfo::exists(QString::fromStdString(current->path))) missingFolders << QString::fromStdString(current->name);
    for (const MediaAsset& a : project.assets) {
        if (hidden(a) || !matches(a)) continue;
        if (current) {
            if (!inFolder(a, *current)) continue;
        } else if (project.folders) {
            bool inside = false;
            for (auto& f : *project.folders) inside = inside || inFolder(a, f);
            if (inside) continue;
        }
        MediaServices::get().ensure(a);
        bool missing = MediaServices::get().failed(a.id) || !QFileInfo::exists(QString::fromStdString(a.resolvedPath()));
        QString label = QString::fromStdString(a.name);
        if (a.kind != MediaKind::image) label += "  " + duration(a.duration);
        auto* item = new QListWidgetItem(label);
        QImage poster = MediaServices::get().poster(a.id);
        if (!poster.isNull() && !missing) item->setIcon(QIcon(QPixmap::fromImage(poster.scaled(icon * devicePixelRatioF(), Qt::KeepAspectRatio, Qt::SmoothTransformation))));
        else item->setIcon(placeholder(a, icon, missing));
        item->setData(kIdRole, QString::fromStdString(a.id.str()));
        item->setData(kTypeRole, "asset");
        item->setToolTip(QString::fromStdString(a.path) + (missing ? "\nFile is missing — use Locate…" : ""));
        item->setSizeHint(thumbs ? QSize(124, 104) : QSize(0, 30));
        list_->addItem(item);
        if (std::find(selected.begin(), selected.end(), a.id) != selected.end()) item->setSelected(true);
        ++shown;
    }
    list_->blockSignals(false);
    empty_->setVisible(project.assets.empty() && !(project.folders && !project.folders->empty()));
    list_->setVisible(!empty_->isVisible());
    banner_->setVisible(!missingFolders.isEmpty());
    if (!missingFolders.isEmpty()) banner_->setText("Folder not found: " + missingFolders.join(", ") + ". Its media cannot be refreshed until the folder is back.");
    Q_UNUSED(shown);
}

void LibraryPanel::openItem(QListWidgetItem* item) {
    if (!doc_ || !item) return;
    if (item->data(kTypeRole).toString() == "folder") {
        doc_->libraryFolder = Uuid::parse(item->data(kIdRole).toString().toStdString());
        rebuild();
        return;
    }
    addSelectedToTimeline();
}

void LibraryPanel::addSelectedToTimeline() {
    auto ids = selectedAssets();
    if (ids.empty() || !doc_) return;
    ops::addAssets(*doc_, ids, doc_->project().snapFrame(doc_->time()));
}

void LibraryPanel::showMenu(const QPoint& global) {
    if (!doc_) return;
    QMenu menu(this);
    auto ids = selectedAssets();
    const MediaAsset* first = ids.empty() ? nullptr : doc_->project().asset(ids.front());
    if (first) {
        menu.addAction("Add to Timeline", this, [this] { addSelectedToTimeline(); });
        auto* match = menu.addAction("Match Sequence to Clip", this, [this, first] {
            if (first) ops::matchSequenceToAsset(*doc_, *first);
        });
        match->setEnabled(first->kind != MediaKind::audio && ids.size() == 1);
        menu.addSeparator();
        menu.addAction("Show in Explorer", this, [first] {
            QProcess::startDetached("explorer.exe", {"/select,", QDir::toNativeSeparators(QString::fromStdString(first->path))});
        });
        menu.addAction("Reload from Disk", this, [this, ids] {
            for (const Uuid& id : ids) ops::reloadAsset(*doc_, id);
        });
        bool missing = !QFileInfo::exists(QString::fromStdString(first->resolvedPath()));
        if (missing)
            menu.addAction("Locate…", this, [this, first] {
                QString path = QFileDialog::getOpenFileName(this, "Locate " + QString::fromStdString(first->name));
                if (!path.isEmpty()) ops::relocateAsset(*doc_, first->id, path);
            });
        menu.addSeparator();
        menu.addAction("Delete", this, [this, ids] {
            bool used = false;
            for (const Clip& c : doc_->project().clips)
                for (const Uuid& id : ids) used = used || c.assetID == id;
            if (used && QMessageBox::question(this, "Delete media", "This media is used on the timeline. Deleting it also removes its clips. Continue?") != QMessageBox::Yes) return;
            ops::removeAssets(*doc_, ids);
        });
        menu.addSeparator();
    }
    if (QAction* a = actions_.value("edit.addText")) menu.addAction(a);
    if (QAction* a = actions_.value("edit.addSolid")) menu.addAction(a);
    if (QAction* a = actions_.value("file.import")) menu.addAction(a);
    menu.addSeparator();
    if (QAction* a = actions_.value("view.thumbnails")) menu.addAction(a);
    if (QAction* a = actions_.value("view.list")) menu.addAction(a);
    menu.exec(global);
}

bool LibraryPanel::eventFilter(QObject* obj, QEvent* e) {
    if (obj == list_->viewport()) {
        if (e->type() == QEvent::MouseMove && AppSettings::instance().thumbnails) {
            auto* me = static_cast<QMouseEvent*>(e);
            if (!(me->buttons() & Qt::LeftButton)) {
                if (auto* item = list_->itemAt(me->position().toPoint())) {
                    if (item->data(kTypeRole).toString() == "asset") {
                        QRect r = list_->visualItemRect(item);
                        double f = (me->position().x() - r.left()) / std::max(1, r.width());
                        if (auto id = Uuid::parse(item->data(kIdRole).toString().toStdString())) emit skim(*id, f);
                        return false;
                    }
                }
                emit skimEnded();
            }
        } else if (e->type() == QEvent::Leave) {
            emit skimEnded();
        }
    }
    return QWidget::eventFilter(obj, e);
}

}  // namespace editroom
