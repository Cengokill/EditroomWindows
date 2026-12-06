#include "ui/ClaudeCli.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QProcessEnvironment>
#include <QStandardPaths>

#include <functional>

namespace editroom {

ClaudeCli::ClaudeCli(QWidget* dialogParent) : QObject(dialogParent), parent_(dialogParent) {}

QString ClaudeCli::locate() {
    QString found = QStandardPaths::findExecutable("claude");
    if (!found.isEmpty()) return found;
    const QString home = QDir::homePath();
    const QStringList candidates = {
        home + "/.local/bin/claude.exe",
        qEnvironmentVariable("LOCALAPPDATA") + "/Microsoft/WinGet/Links/claude.exe",
        qEnvironmentVariable("LOCALAPPDATA") + "/Programs/claude/claude.exe",
        qEnvironmentVariable("APPDATA") + "/npm/claude.cmd",
    };
    for (const QString& c : candidates)
        if (QFileInfo::exists(c)) return c;
    return {};
}

void ClaudeCli::start(const QString& program, const QStringList& args, const QString& stdinText, std::function<void(int, const QString&, const QString&)> done) {
    QString exe = program;
    QStringList arguments = args;
    if (program.endsWith(".cmd", Qt::CaseInsensitive) || program.endsWith(".bat", Qt::CaseInsensitive)) {
        arguments.prepend(QDir::toNativeSeparators(program));
        arguments.prepend("/c");
        exe = "cmd.exe";
    }
    proc_ = new QProcess(this);
    // An empty folder of its own, so Claude reads no project's settings or notes.
    QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/Magic";
    QDir().mkpath(folder);
    proc_->setWorkingDirectory(folder);
    QProcess* p = proc_;
    connect(p, &QProcess::errorOccurred, this, [this, p, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart || proc_ != p) return;
        proc_ = nullptr;
        p->deleteLater();
        done(-1, {}, "The program could not be started.");
    });
    connect(p, &QProcess::finished, this, [this, p, done](int code, QProcess::ExitStatus) {
        QString out = QString::fromUtf8(p->readAllStandardOutput());
        QString err = QString::fromUtf8(p->readAllStandardError());
        if (proc_ == p) proc_ = nullptr;
        p->deleteLater();
        done(code, out, err);
    });
    p->start(exe, arguments);
    if (!stdinText.isEmpty()) p->write(stdinText.toUtf8());
    p->closeWriteChannel();
}

void ClaudeCli::finishWith(const QString& message, bool notInstalled) { emit failed(message, notInstalled); }

void ClaudeCli::run(const QString& brief, const QString& model, const QString& effort) {
    if (proc_) return;
    stopped_ = false;
    brief_ = brief;
    model_ = model;
    effort_ = effort;
    path_ = locate();
    if (path_.isEmpty()) {
        finishWith("Magic uses Claude through Claude Code, with your Claude plan. Claude Code is not installed on this PC.", true);
        return;
    }
    emit status("Checking your Claude sign-in…");
    checkSignIn();
}

void ClaudeCli::checkSignIn() {
    start(path_, {"auth", "status", "--json"}, {}, [this](int, const QString& out, const QString&) {
        if (stopped_) return;
        bool loggedIn = QJsonDocument::fromJson(out.toUtf8()).object().value("loggedIn").toBool();
        if (loggedIn) ask();
        else signIn();
    });
}

void ClaudeCli::signIn() {
    auto answer = QMessageBox::question(parent_, "Sign in to Claude",
                                        "Magic uses Claude through Claude Code on this PC, with your Claude plan.\nIt needs signing in once, in your browser.",
                                        QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok);
    if (answer != QMessageBox::Ok) {
        finishWith("Not signed in to Claude.");
        return;
    }
    emit status("Sign in to Claude in your browser…");
    start(path_, {"auth", "login", "--claudeai"}, {}, [this](int, const QString& out, const QString&) {
        if (stopped_) return;
        start(path_, {"auth", "status", "--json"}, {}, [this, out](int, const QString& out2, const QString&) {
            if (stopped_) return;
            if (QJsonDocument::fromJson(out2.toUtf8()).object().value("loggedIn").toBool()) ask();
            else finishWith(out.isEmpty() ? "Signing in did not finish." : out.left(600));
        });
    });
}

void ClaudeCli::ask() {
    emit status("Claude is thinking…");
    QStringList args = {"-p", "--output-format", "json", "--no-session-persistence", "--permission-mode", "dontAsk", "--tools", ""};
    if (!model_.isEmpty()) args << "--model" << model_;
    if (!effort_.isEmpty()) args << "--effort" << effort_;
    start(path_, args, brief_, [this](int code, const QString& out, const QString& err) {
        if (stopped_) return;
        QString lower = (out + err).toLower();
        bool expired = lower.contains("not logged in") || lower.contains("/login") || lower.contains("401") || lower.contains("unauthorized") || lower.contains("oauth");
        if (code != 0 && out.trimmed().isEmpty()) {
            finishWith(expired ? "Your Claude sign-in expired. Send the request again to sign in." : (err.trimmed().isEmpty() ? QString("Claude stopped with code %1.").arg(code) : err.trimmed().left(600)));
            return;
        }
        emit answer(out);
    });
}

void ClaudeCli::install() {
    if (proc_) return;
    stopped_ = false;
    emit status("Installing Claude Code…");
    start("winget", {"install", "--id", "Anthropic.ClaudeCode", "-e", "--accept-package-agreements", "--accept-source-agreements"}, {}, [this](int code, const QString& out, const QString&) {
        if (!locate().isEmpty()) emit status("Claude Code is installed. Send your request.");
        else finishWith(QString("The installation did not finish (code %1).\n%2").arg(code).arg(out.right(400)));
    });
}

void ClaudeCli::stop() {
    stopped_ = true;
    if (proc_) {
        QProcess* p = proc_;
        proc_ = nullptr;
        p->disconnect(this);
        p->kill();
        p->deleteLater();
    }
}

}  // namespace editroom
