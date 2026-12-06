#pragma once

#include <QObject>
#include <functional>
#include <QProcess>
#include <QString>
#include <QStringList>

class QWidget;

namespace editroom {

// Runs Claude Code (`claude`) on this PC with the person's own Claude plan: checks the sign-in
// (browser sign-in once), then asks it for an edit. Nothing is billed through an API key.
class ClaudeCli : public QObject {
    Q_OBJECT
public:
    explicit ClaudeCli(QWidget* dialogParent);
    static QString locate();  // full path of claude, or empty
    bool busy() const { return proc_ != nullptr; }
    void run(const QString& brief, const QString& model = {}, const QString& effort = {});
    void install();           // winget install Anthropic.ClaudeCode
    void stop();

signals:
    void status(const QString& text);
    void answer(const QString& output);                     // JSON printed by claude
    void failed(const QString& message, bool notInstalled);

private:
    void start(const QString& program, const QStringList& args, const QString& stdinText, std::function<void(int, const QString&, const QString&)> done);
    void checkSignIn();
    void signIn();
    void ask();
    void finishWith(const QString& message, bool notInstalled = false);
    QString path_, brief_, model_, effort_;
    QProcess* proc_ = nullptr;
    bool stopped_ = false;
    QWidget* parent_ = nullptr;
};

}  // namespace editroom
