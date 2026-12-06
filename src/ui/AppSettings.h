#pragma once

#include <QKeySequence>
#include <QList>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>

namespace editroom {

struct ActionDef {
    QString id, label, group;
    QString defaultKey;  // QKeySequence portable text; extra alternatives separated by " | "
};

// Every user-assignable command, in the order the Shortcuts tab lists them.
const QList<ActionDef>& actionDefs();

// Persistent preferences (Settings window). Singleton; emits changed() after any edit.
class AppSettings : public QObject {
    Q_OBJECT
public:
    static AppSettings& instance();

    QString theme = "Dark";  // Dark, Grey, Amber, Light, Auto
    bool thumbnails = true;  // library: thumbnails vs list
    bool smpteTimecode = true;
    bool autosave = true;
    QString transcriptionLanguage = "English";
    bool fcpxmlExport = false;
    bool magicEnabled = true;
    bool magicShowWork = true;
    bool connectClaude = false, connectChatGPT = false, connectClaudeCode = false;
    bool mcpAllowed = false;
    QString claudeModel;   // "" = Claude Code default, or sonnet / opus / haiku
    QString claudeEffort;  // "" = default, low, medium, high, xhigh, max
    bool autoUpdates = true;
    // Timeline toggles
    bool strip = true, snap = true, sticky = true, skim = true, scrubAudio = true;
    QStringList recent;
    QMap<QString, QString> shortcuts;  // only overrides

    QList<QKeySequence> keys(const QString& id) const;
    QString keyText(const QString& id) const;
    void setKey(const QString& id, const QString& text);
    void resetKeys();
    void addRecent(const QString& path);
    void load();
    void save();
    void notify() { emit changed(); }

signals:
    void changed();

private:
    AppSettings() = default;
};

}  // namespace editroom
