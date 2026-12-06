#include "ui/AppSettings.h"

#include <QSettings>

namespace editroom {

const QList<ActionDef>& actionDefs() {
    static const QList<ActionDef> defs = {
        {"file.new", "New Tab", "File", "Ctrl+N | Ctrl+T"},
        {"file.open", "Open…", "File", "Ctrl+O"},
        {"file.save", "Save", "File", "Ctrl+S"},
        {"file.saveAs", "Save As…", "File", "Ctrl+Shift+S"},
        {"file.import", "Import Media…", "File", "Ctrl+I"},
        {"file.export", "Export…", "File", "Ctrl+E"},
        {"file.close", "Close Tab", "File", "Ctrl+W"},
        {"tab.prev", "Previous Tab", "File", "Ctrl+Shift+["},
        {"tab.next", "Next Tab", "File", "Ctrl+Shift+]"},
        {"edit.undo", "Undo", "Edit", "Ctrl+Z"},
        {"edit.redo", "Redo", "Edit", "Ctrl+Shift+Z | Ctrl+Y"},
        {"edit.cut", "Cut", "Edit", "Ctrl+X"},
        {"edit.copy", "Copy", "Edit", "Ctrl+C"},
        {"edit.paste", "Paste", "Edit", "Ctrl+V"},
        {"edit.duplicate", "Duplicate", "Edit", "Ctrl+Shift+D"},
        {"edit.selectAll", "Select All", "Edit", "Ctrl+A"},
        {"edit.delete", "Delete", "Edit", "Backspace | Delete"},
        {"edit.rippleDelete", "Ripple Delete", "Edit", "Shift+Backspace | Shift+Delete"},
        {"edit.addText", "Add Text", "Edit", "Alt+T"},
        {"edit.addSolid", "Add Solid", "Edit", ""},
        {"edit.closeGaps", "Close All Gaps", "Edit", ""},
        {"track.addVideo", "Add Video Track", "Edit", ""},
        {"track.addAudio", "Add Audio Track", "Edit", ""},
        {"tool.select", "Selection Tool", "Tools", "V | A"},
        {"tool.blade", "Cut Tool", "Tools", "C"},
        {"clip.split", "Split", "Clip", "Ctrl+K"},
        {"clip.detach", "Detach Audio", "Clip", "Ctrl+Shift+L"},
        {"clip.reveal", "Reveal in Media", "Clip", "Shift+F"},
        {"clip.freeze", "Freeze Frame", "Clip", "Alt+F"},
        {"clip.reverse", "Reverse", "Clip", "Alt+R"},
        {"clip.copyProps", "Copy Properties", "Clip", "Alt+Ctrl+C"},
        {"clip.pasteProps", "Paste Properties", "Clip", "Alt+Ctrl+V"},
        {"clip.copyGrade", "Copy Grade", "Clip", "Shift+Ctrl+C"},
        {"clip.pasteGrade", "Paste Grade", "Clip", "Shift+Ctrl+V"},
        {"clip.matchSequence", "Match Sequence to Clip", "Clip", ""},
        {"clip.evenOut", "Even Out Levels", "Clip", ""},
        {"clip.removeFades", "Remove Fades", "Clip", ""},
        {"mark.marker", "Add Marker", "Mark", "M"},
        {"mark.in", "Mark In", "Mark", "I"},
        {"mark.out", "Mark Out", "Mark", "O"},
        {"mark.clear", "Clear In/Out", "Mark", "Shift+X"},
        {"mark.rippleStart", "Ripple Trim Start to Playhead", "Mark", "Q"},
        {"mark.rippleEnd", "Ripple Trim End to Playhead", "Mark", "W"},
        {"view.strip", "Filmstrip", "View", ""},
        {"view.snap", "Snapping", "View", "S"},
        {"view.sticky", "Sticky Clips", "View", "R"},
        {"view.skim", "Skimming", "View", "K"},
        {"view.audio", "Audio While Scrubbing", "View", "Shift+S"},
        {"view.zoomFit", "Zoom to Fit", "View", "Shift+Z"},
        {"view.zoomIn", "Zoom In", "View", "Ctrl+= | Ctrl++"},
        {"view.zoomOut", "Zoom Out", "View", "Ctrl+-"},
        {"view.fullscreen", "Full Screen Viewer", "View", "F"},
        {"view.thumbnails", "Library as Thumbnails", "View", ""},
        {"view.list", "Library as List", "View", ""},
        {"play.toggle", "Play / Pause", "Playback", "Space"},
        {"play.prevEdit", "Previous Edit", "Playback", "Up | Shift+Left"},
        {"play.nextEdit", "Next Edit", "Playback", "Down | Shift+Right"},
        {"play.prevFrame", "Previous Frame", "Playback", "Left"},
        {"play.nextFrame", "Next Frame", "Playback", "Right"},
        {"play.loop", "Loop", "Playback", "L"},
        {"play.start", "Go to Start", "Playback", "Home"},
        {"play.end", "Go to End", "Playback", "End"},
        {"app.escape", "Clear Selection", "App", "Esc"},
        {"app.settings", "Settings…", "App", "Ctrl+,"},
        {"app.about", "About Editroom", "App", ""},
        {"app.updates", "Check for Updates…", "App", ""},
        {"magic.open", "Magic", "App", "Ctrl+M"},
    };
    return defs;
}

AppSettings& AppSettings::instance() {
    static AppSettings s;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        s.load();
    }
    return s;
}

static QList<QKeySequence> parseKeys(const QString& text) {
    QList<QKeySequence> out;
    for (const QString& part : text.split('|', Qt::SkipEmptyParts)) {
        QKeySequence k(part.trimmed(), QKeySequence::PortableText);
        if (!k.isEmpty()) out << k;
    }
    return out;
}

QList<QKeySequence> AppSettings::keys(const QString& id) const {
    if (shortcuts.contains(id)) return parseKeys(shortcuts[id]);
    for (const auto& d : actionDefs())
        if (d.id == id) return parseKeys(d.defaultKey);
    return {};
}

QString AppSettings::keyText(const QString& id) const {
    QStringList parts;
    for (const auto& k : keys(id)) parts << k.toString(QKeySequence::NativeText);
    return parts.join(" / ");
}

void AppSettings::setKey(const QString& id, const QString& text) {
    QString def;
    for (const auto& d : actionDefs())
        if (d.id == id) def = d.defaultKey;
    if (text == def) shortcuts.remove(id);
    else shortcuts[id] = text;
}

void AppSettings::resetKeys() { shortcuts.clear(); }

void AppSettings::addRecent(const QString& path) {
    recent.removeAll(path);
    recent.prepend(path);
    while (recent.size() > 10) recent.removeLast();
    save();
}

void AppSettings::load() {
    QSettings s("Editroom", "Editroom");
    theme = s.value("theme", theme).toString();
    thumbnails = s.value("thumbnails", thumbnails).toBool();
    smpteTimecode = s.value("smpteTimecode", smpteTimecode).toBool();
    autosave = s.value("autosave", autosave).toBool();
    transcriptionLanguage = s.value("transcriptionLanguage", transcriptionLanguage).toString();
    fcpxmlExport = s.value("fcpxmlExport", fcpxmlExport).toBool();
    magicEnabled = s.value("magicEnabled", magicEnabled).toBool();
    magicShowWork = s.value("magicShowWork", magicShowWork).toBool();
    connectClaude = s.value("connectClaude", false).toBool();
    connectChatGPT = s.value("connectChatGPT", false).toBool();
    connectClaudeCode = s.value("connectClaudeCode", false).toBool();
    mcpAllowed = s.value("mcpAllowed", false).toBool();
    claudeModel = s.value("claudeModel", "sonnet").toString();
    claudeEffort = s.value("claudeEffort").toString();
    autoUpdates = s.value("autoUpdates", true).toBool();
    strip = s.value("strip", true).toBool();
    snap = s.value("snap", true).toBool();
    sticky = s.value("sticky", true).toBool();
    skim = s.value("skim", true).toBool();
    scrubAudio = s.value("scrubAudio", true).toBool();
    recent = s.value("recent").toStringList();
    s.beginGroup("shortcuts");
    for (const QString& k : s.childKeys()) shortcuts[QString(k).replace('/', '.')] = s.value(k).toString();
    s.endGroup();
}

void AppSettings::save() {
    QSettings s("Editroom", "Editroom");
    s.setValue("theme", theme);
    s.setValue("thumbnails", thumbnails);
    s.setValue("smpteTimecode", smpteTimecode);
    s.setValue("autosave", autosave);
    s.setValue("transcriptionLanguage", transcriptionLanguage);
    s.setValue("fcpxmlExport", fcpxmlExport);
    s.setValue("magicEnabled", magicEnabled);
    s.setValue("magicShowWork", magicShowWork);
    s.setValue("connectClaude", connectClaude);
    s.setValue("connectChatGPT", connectChatGPT);
    s.setValue("connectClaudeCode", connectClaudeCode);
    s.setValue("mcpAllowed", mcpAllowed);
    s.setValue("claudeModel", claudeModel);
    s.setValue("claudeEffort", claudeEffort);
    s.setValue("autoUpdates", autoUpdates);
    s.setValue("strip", strip);
    s.setValue("snap", snap);
    s.setValue("sticky", sticky);
    s.setValue("skim", skim);
    s.setValue("scrubAudio", scrubAudio);
    s.setValue("recent", recent);
    s.remove("shortcuts");
    s.beginGroup("shortcuts");
    for (auto it = shortcuts.begin(); it != shortcuts.end(); ++it) s.setValue(QString(it.key()).replace('.', '/'), it.value());
    s.endGroup();
}

}  // namespace editroom
