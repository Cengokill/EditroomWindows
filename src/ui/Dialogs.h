#pragma once

#include "magic/ClaudeBackend.h"
#include "ui/EditorDoc.h"

#include <QDialog>
#include <QPointer>

class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;

namespace editroom {

// Settings window (Ctrl+,): General, Shortcuts, Magic, Updates.
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* parent = nullptr);
    void showTab(int index);

private:
    QWidget* generalTab();
    QWidget* shortcutsTab();
    QWidget* magicTab();
    QWidget* updatesTab();
    QTabWidget* tabs_ = nullptr;
};

class AboutDialog : public QDialog {
    Q_OBJECT
public:
    explicit AboutDialog(QWidget* parent = nullptr);
};

// Magic popover: Claude / ChatGPT / Local, @ mentions, a pass history with Undo per pass.
class MagicPopover : public QDialog {
    Q_OBJECT
public:
    explicit MagicPopover(QWidget* parent = nullptr);
    void setDoc(EditorDoc* doc);
    void focusInput();

private:
    void send();
    void rebuildHistory();
    void insertMention();
    EditorDoc* doc_ = nullptr;
    QTabWidget* tabs_ = nullptr;
    QPlainTextEdit* input_ = nullptr;
    QPushButton *send_ = nullptr, *undo_ = nullptr, *mention_ = nullptr;
    QListWidget* history_ = nullptr;
    QLabel* note_ = nullptr;
    void sendClaude(const QString& request);
    void refreshTab();
    void applyAnswer(const QString& output);
    class ClaudeCli* cli_ = nullptr;
    QPushButton *stop_ = nullptr, *install_ = nullptr;
    QWidget* options_ = nullptr;
    ClaudeRequest pending_;
    QString pendingText_;
    QPointer<EditorDoc> pendingDoc_;
    bool busy_ = false;
    int passes_ = 0;
};

}  // namespace editroom
