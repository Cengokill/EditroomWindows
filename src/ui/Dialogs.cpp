#include "ui/Dialogs.h"

#include "app/Services.h"
#include "magic/ClaudeBackend.h"
#include "ui/ClaudeCli.h"
#include "magic/LocalMagic.h"
#include "ui/AppSettings.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QUrl>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QPointer>
#include <QMetaObject>
#include <thread>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace editroom {

static QCheckBox* settingCheck(const QString& text, bool value, std::function<void(bool)> apply) {
    auto* c = new QCheckBox(text);
    c->setChecked(value);
    QObject::connect(c, &QCheckBox::toggled, c, [apply](bool on) {
        apply(on);
        AppSettings::instance().save();
        AppSettings::instance().notify();
    });
    return c;
}

SettingsDialog::SettingsDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle("Settings");
    auto* layout = new QVBoxLayout(this);
    tabs_ = new QTabWidget;
    tabs_->addTab(generalTab(), "General");
    tabs_->addTab(shortcutsTab(), "Shortcuts");
    tabs_->addTab(magicTab(), "Magic");
    tabs_->addTab(updatesTab(), "Updates");
    layout->addWidget(tabs_);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::accept);
    layout->addWidget(box);
    resize(640, 560);
}

void SettingsDialog::showTab(int index) { tabs_->setCurrentIndex(index); }

QWidget* SettingsDialog::generalTab() {
    auto& s = AppSettings::instance();
    auto* w = new QWidget;
    auto* f = new QFormLayout(w);
    auto* theme = new QComboBox;
    theme->addItems({"Dark", "Grey", "Amber", "Light", "Auto"});
    theme->setCurrentText(s.theme);
    connect(theme, &QComboBox::currentTextChanged, w, [](const QString& t) {
        auto& st = AppSettings::instance();
        st.theme = t;
        applyTheme(t);
        st.save();
        st.notify();
    });
    f->addRow("Theme", theme);
    auto* lib = new QComboBox;
    lib->addItems({"Thumbnails", "List"});
    lib->setCurrentIndex(s.thumbnails ? 0 : 1);
    connect(lib, &QComboBox::currentIndexChanged, w, [](int i) {
        auto& st = AppSettings::instance();
        st.thumbnails = i == 0;
        st.save();
        st.notify();
    });
    f->addRow("Media library", lib);
    auto* tc = new QComboBox;
    tc->addItems({"Timecode (00:00:00:00)", "Plain time (0:00.0)"});
    tc->setCurrentIndex(s.smpteTimecode ? 0 : 1);
    connect(tc, &QComboBox::currentIndexChanged, w, [](int i) {
        auto& st = AppSettings::instance();
        st.smpteTimecode = i == 0;
        st.save();
        st.notify();
    });
    f->addRow("Time display", tc);
    f->addRow("", settingCheck("Autosave open projects", s.autosave, [](bool on) { AppSettings::instance().autosave = on; }));
    auto* lang = new QComboBox;
    lang->addItems({"English", "Français", "Español", "Deutsch", "Italiano", "Português", "日本語"});
    lang->setCurrentText(s.transcriptionLanguage);
    connect(lang, &QComboBox::currentTextChanged, w, [](const QString& t) {
        AppSettings::instance().transcriptionLanguage = t;
        AppSettings::instance().save();
    });
    f->addRow("Transcription language", lang);
    auto* note = new QLabel("Transcription and captions need a speech model, which this Windows build does not include yet.");
    note->setWordWrap(true);
    note->setStyleSheet("color:" + themePalette().dim.name());
    f->addRow("", note);
    f->addRow("", settingCheck("Offer FCPXML in the export window", s.fcpxmlExport, [](bool on) { AppSettings::instance().fcpxmlExport = on; }));
    return w;
}

QWidget* SettingsDialog::shortcutsTab() {
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    auto* table = new QTableWidget;
    table->setColumnCount(3);
    table->setHorizontalHeaderLabels({"Group", "Action", "Shortcut"});
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->verticalHeader()->setVisible(false);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    auto fill = [table] {
        const auto& defs = actionDefs();
        table->setRowCount(defs.size());
        for (int i = 0; i < defs.size(); ++i) {
            const ActionDef& d = defs[i];
            table->setItem(i, 0, new QTableWidgetItem(d.group));
            table->setItem(i, 1, new QTableWidgetItem(d.label));
            auto* edit = new QKeySequenceEdit;
            auto keys = AppSettings::instance().keys(d.id);
            if (!keys.isEmpty()) edit->setKeySequence(keys.first());
            edit->setMaximumSequenceLength(1);
            QString id = d.id;
            QObject::connect(edit, &QKeySequenceEdit::editingFinished, edit, [edit, id] {
                auto& st = AppSettings::instance();
                st.setKey(id, edit->keySequence().toString(QKeySequence::PortableText));
                st.save();
                st.notify();
            });
            table->setCellWidget(i, 2, edit);
        }
    };
    fill();
    v->addWidget(table);
    auto* reset = new QPushButton("Reset All to Defaults");
    connect(reset, &QPushButton::clicked, w, [fill] {
        auto& st = AppSettings::instance();
        st.resetKeys();
        st.save();
        st.notify();
        fill();
    });
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    row->addWidget(reset);
    v->addLayout(row);
    return w;
}

QWidget* SettingsDialog::magicTab() {
    auto& s = AppSettings::instance();
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    v->addWidget(settingCheck("Enable Magic", s.magicEnabled, [](bool on) { AppSettings::instance().magicEnabled = on; }));
    v->addWidget(settingCheck("Show what Magic does while it works", s.magicShowWork, [](bool on) { AppSettings::instance().magicShowWork = on; }));
    auto* title = new QLabel("<b>Connect an assistant</b>");
    v->addWidget(title);
    v->addWidget(settingCheck("Claude", s.connectClaude, [](bool on) { AppSettings::instance().connectClaude = on; }));
    v->addWidget(settingCheck("ChatGPT", s.connectChatGPT, [](bool on) { AppSettings::instance().connectChatGPT = on; }));
    v->addWidget(settingCheck("Claude Code", s.connectClaudeCode, [](bool on) { AppSettings::instance().connectClaudeCode = on; }));
    v->addWidget(settingCheck("Allow assistants to edit through MCP", s.mcpAllowed, [](bool on) { AppSettings::instance().mcpAllowed = on; }));
    auto* note = new QLabel("Assistants reach Editroom through its MCP server: start it with <code>Editroom.exe --mcp</code> and add that command to the assistant's MCP configuration. "
                            "Without a connection Magic runs its local commands (titles, cuts, speed, volume).");
    note->setWordWrap(true);
    note->setStyleSheet("color:" + themePalette().dim.name());
    v->addWidget(note);
    v->addStretch(1);
    return w;
}

QWidget* SettingsDialog::updatesTab() {
    auto& s = AppSettings::instance();
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    v->addWidget(new QLabel(QString("Editroom %1").arg(QCoreApplication::applicationVersion())));
    v->addWidget(settingCheck("Check for updates automatically", s.autoUpdates, [](bool on) { AppSettings::instance().autoUpdates = on; }));
    auto* result = new QLabel;
    result->setWordWrap(true);
    auto* check = new QPushButton("Check for Updates…");
    connect(check, &QPushButton::clicked, w, [result] {
        std::string message;
        checkUpdate(&message);
        result->setText(QString::fromStdString(message));
    });
    v->addWidget(check, 0, Qt::AlignLeft);
    v->addWidget(result);
    v->addStretch(1);
    return w;
}

AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle("About Editroom");
    auto* v = new QVBoxLayout(this);
    auto* title = new QLabel("<h2>Editroom</h2>");
    title->setAlignment(Qt::AlignCenter);
    v->addWidget(title);
    auto* text = new QLabel(QString("Version %1<br>A fast video editor for cuts, titles, colour and sound.<br><br>"
                                    "Built with Qt, FFmpeg (LGPL) and Direct3D 11.").arg(QCoreApplication::applicationVersion()));
    text->setAlignment(Qt::AlignCenter);
    text->setTextFormat(Qt::RichText);
    v->addWidget(text);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::accept);
    v->addWidget(box);
    setFixedSize(sizeHint().expandedTo(QSize(380, 200)));
}

MagicPopover::MagicPopover(QWidget* parent) : QDialog(parent) {
    setWindowTitle("Magic");
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    auto* v = new QVBoxLayout(this);
    tabs_ = new QTabWidget;
    for (const char* name : {"Claude", "ChatGPT", "Local"}) tabs_->addTab(new QWidget, name);
    tabs_->setMaximumHeight(34);
    v->addWidget(tabs_);
    cli_ = new ClaudeCli(this);
    stop_ = new QPushButton("Stop");
    stop_->hide();
    install_ = new QPushButton("Install Claude Code");
    install_->hide();
    v->addWidget(install_);
    connect(install_, &QPushButton::clicked, this, [this] {
        install_->hide();
        busy_ = true;
        refreshTab();
        cli_->install();
    });
    connect(stop_, &QPushButton::clicked, this, [this] {
        cli_->stop();
        busy_ = false;
        note_->setText("Stopped.");
        refreshTab();
    });
    connect(cli_, &ClaudeCli::status, this, [this](const QString& t) {
        note_->setText(t);
        if (t.startsWith("Claude Code is installed")) {
            busy_ = false;
            refreshTab();
            note_->setText(t);
        }
    });
    connect(cli_, &ClaudeCli::failed, this, [this](const QString& m, bool notInstalled) {
        busy_ = false;
        refreshTab();
        note_->setText(m);
        install_->setVisible(notInstalled);
    });
    connect(cli_, &ClaudeCli::answer, this, &MagicPopover::applyAnswer);
    options_ = new QWidget;
    auto* oh = new QHBoxLayout(options_);
    oh->setContentsMargins(0, 0, 0, 0);
    auto* model = new QComboBox;
    model->addItem("Model: Claude Code default", "");
    model->addItem("Sonnet", "sonnet");
    model->addItem("Opus", "opus");
    model->addItem("Haiku", "haiku");
    model->setCurrentIndex(std::max(0, model->findData(AppSettings::instance().claudeModel)));
    auto* effort = new QComboBox;
    effort->addItem("Effort: default", "");
    for (const char* e : {"low", "medium", "high", "xhigh", "max"}) effort->addItem(QString(e).left(1).toUpper() + QString(e).mid(1), e);
    effort->setCurrentIndex(std::max(0, effort->findData(AppSettings::instance().claudeEffort)));
    oh->addWidget(model, 1);
    oh->addWidget(effort, 1);
    v->addWidget(options_);
    connect(model, &QComboBox::currentIndexChanged, this, [model](int) {
        AppSettings::instance().claudeModel = model->currentData().toString();
        AppSettings::instance().save();
    });
    connect(effort, &QComboBox::currentIndexChanged, this, [effort](int) {
        AppSettings::instance().claudeEffort = effort->currentData().toString();
        AppSettings::instance().save();
    });
    input_ = new QPlainTextEdit;
    input_->setPlaceholderText("Ask Magic to edit. Use @ to mention a clip or @playhead.");
    input_->setFixedHeight(80);
    v->addWidget(input_);
    auto* row = new QHBoxLayout;
    mention_ = new QPushButton("@");
    mention_->setFixedWidth(32);
    undo_ = new QPushButton("Undo Last Pass");
    send_ = new QPushButton("Send");
    send_->setDefault(true);
    row->addWidget(mention_);
    row->addStretch(1);
    row->addWidget(undo_);
    row->addWidget(stop_);
    row->addWidget(send_);
    v->addLayout(row);
    note_ = new QLabel;
    note_->setWordWrap(true);
    note_->setStyleSheet("color:" + themePalette().dim.name());
    v->addWidget(note_);
    history_ = new QListWidget;
    history_->setMaximumHeight(130);
    v->addWidget(history_);
    resize(460, 420);
    connect(send_, &QPushButton::clicked, this, &MagicPopover::send);
    connect(mention_, &QPushButton::clicked, this, &MagicPopover::insertMention);
    connect(undo_, &QPushButton::clicked, this, [this] {
        if (doc_ && passes_ > 0 && doc_->undo()) {
            --passes_;
            note_->setText("Last pass undone.");
            rebuildHistory();
        }
    });
    connect(history_, &QListWidget::itemActivated, this, [this](QListWidgetItem* i) { input_->setPlainText(i->data(Qt::UserRole).toString()); });
    connect(input_, &QPlainTextEdit::textChanged, this, [this] {
        if (input_->toPlainText().endsWith('@')) insertMention();
    });
    connect(tabs_, &QTabWidget::currentChanged, this, [this](int) { refreshTab(); });
    tabs_->setCurrentIndex(0);
    refreshTab();
}

void MagicPopover::refreshTab() {
    int i = tabs_->currentIndex();
    bool usable = i == 2 || i == 0;
    options_->setVisible(i == 0);
    input_->setEnabled(usable && !busy_);
    send_->setEnabled(usable && !busy_);
    send_->setVisible(!(busy_ && i == 0));
    stop_->setVisible(busy_ && i == 0);
    mention_->setEnabled(usable && !busy_);
    if (i != 0) install_->hide();
    if (busy_) return;
    if (i == 0) note_->setText("Claude edits your timeline from a plain-language request, using your own Claude plan through Claude Code.");
    else if (i == 1) note_->setText("ChatGPT is not connected in this version. Use Claude or Local.");
    else note_->setText(QString::fromUtf8(localBrainUnavailable()));
}

void MagicPopover::setDoc(EditorDoc* doc) {
    doc_ = doc;
    passes_ = 0;
    rebuildHistory();
}

void MagicPopover::focusInput() { input_->setFocus(); }

void MagicPopover::rebuildHistory() {
    history_->clear();
    if (!doc_) return;
    const auto& h = doc_->project().magicHistory;
    if (!h) return;
    for (auto it = h->rbegin(); it != h->rend(); ++it) {
        auto* item = new QListWidgetItem(QString::fromStdString(it->text), history_);
        item->setData(Qt::UserRole, QString::fromStdString(it->text));
    }
}

void MagicPopover::insertMention() {
    if (!doc_) return;
    QMenu menu(this);
    menu.addAction("@playhead");
    menu.addSeparator();
    for (const Clip& c : doc_->project().clips) {
        QString name = c.kind == ClipKind::text ? QString::fromStdString(c.text.string) : c.assetID && doc_->project().asset(c.assetID) ? QString::fromStdString(doc_->project().asset(c.assetID)->name) : QString("Solid");
        menu.addAction(name);
        if (menu.actions().size() > 22) break;
    }
    QAction* chosen = menu.exec(mapToGlobal(mention_->geometry().bottomLeft()));
    if (!chosen) return;
    QString text = input_->toPlainText();
    if (text.endsWith('@')) text.chop(1);
    QString token = chosen->text().startsWith('@') ? chosen->text() : "@" + chosen->text();
    input_->setPlainText(text + token + " ");
    input_->moveCursor(QTextCursor::End);
}

void MagicPopover::send() {
    if (!doc_) return;
    QString request = input_->toPlainText().trimmed();
    if (request.isEmpty() || busy_) return;
    if (tabs_->currentIndex() == 0) {
        sendClaude(request);
        return;
    }
    Project copy = doc_->project();
    MagicResult r = applyLocalMagic(copy, request.toStdString(), doc_->time());
    if (r.changed) {
        auto history = copy.magicHistory.value_or(std::vector<MagicHistoryEntry>{});
        history.push_back({request.toStdString(), "Local"});
        copy.magicHistory = history;
        doc_->edit([&](Project& p) { p = copy; });
        ++passes_;
    }
    note_->setText(QString::fromStdString(r.note));
    if (r.changed) input_->clear();
    rebuildHistory();
}

void MagicPopover::sendClaude(const QString& request) {
    pending_ = buildClaudeRequest(doc_->project(), doc_->selection, doc_->time(), request.toStdString());
    pendingText_ = request;
    pendingDoc_ = doc_;
    busy_ = true;
    refreshTab();
    note_->setText("Starting Claude…");
    cli_->run(QString::fromStdString(pending_.brief), AppSettings::instance().claudeModel, AppSettings::instance().claudeEffort);
}

void MagicPopover::applyAnswer(const QString& output) {
    busy_ = false;
    refreshTab();
    {
        QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/Magic";
        QDir().mkpath(dir);
        QFile f(dir + "/last-answer.json");
        if (f.open(QIODevice::WriteOnly)) f.write(output.toUtf8());
    }
    EditorDoc* doc = pendingDoc_;
    if (!doc) return;
    Project copy = doc->project();
    MagicResult r = applyClaudeAnswer(copy, pending_, output.toStdString());
    if (r.changed) {
        auto history = copy.magicHistory.value_or(std::vector<MagicHistoryEntry>{});
        history.push_back({pendingText_.toStdString(), "Claude"});
        copy.magicHistory = history;
        doc->edit([&](Project& p) { p = copy; });
        ++passes_;
        input_->clear();
    }
    note_->setText(QString::fromStdString(r.note));
    rebuildHistory();
}

}  // namespace editroom
