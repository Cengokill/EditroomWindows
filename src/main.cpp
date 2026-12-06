#include "mcp/McpServer.h"
#include "media/Decoder.h"
#include "ui/AppSettings.h"
#include "ui/MainWindow.h"
#include "ui/PopupStyler.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCoreApplication>
#include <QIcon>
#include <QTimer>

#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {
// --bench <media>: decoder timings (open, thumbnails, sequential playback, random seeks), no UI.
int benchMedia(const std::string& path, bool hardware) {
    using Clock = std::chrono::steady_clock;
    auto ms = [](Clock::time_point a) { return std::chrono::duration<double, std::milli>(Clock::now() - a).count(); };
    editroom::Decoder d;
    auto t0 = Clock::now();
    if (!d.open(path, nullptr, hardware, nullptr)) {
        std::printf("cannot open %s\n", path.c_str());
        return 1;
    }
    std::printf("open: %.1f ms (%dx%d, %.1f s, %s, %s)\n", ms(t0), d.info().width, d.info().height, d.info().duration, d.info().codec.c_str(), d.usesHardware() ? "GPU" : "CPU");
    double dur = (std::max)(1.0, d.info().duration);
    editroom::Frame f;
    d.setMaxWidth(224);
    d.setKeyframesOnly(true);
    t0 = Clock::now();
    for (int i = 0; i < 12; ++i) d.frameAt(dur * (i + 0.5) / 12, f);
    std::printf("12 keyframe thumbnails: %.1f ms\n", ms(t0));
    d.setKeyframesOnly(false);
    t0 = Clock::now();
    for (int i = 0; i < 12; ++i) d.frameAt(dur * (i + 0.5) / 12, f);
    std::printf("12 exact thumbnails: %.1f ms\n", ms(t0));
    d.setMaxWidth(960);
    t0 = Clock::now();
    int n = 0;
    double fps = d.info().fps > 0 ? d.info().fps : 30;
    for (int i = 0; i < 90 && i / fps < dur; ++i, ++n) d.frameAt(i / fps, f);
    std::printf("sequential playback 960 px: %.2f ms/frame over %d frames\n", ms(t0) / (std::max)(1, n), n);
    t0 = Clock::now();
    for (int i = 0; i < 10; ++i) d.frameAt(std::fmod(i * 7.31, dur), f);
    std::printf("10 random exact seeks: %.1f ms each\n", ms(t0) / 10);
    d.setKeyframesOnly(true);
    t0 = Clock::now();
    for (int i = 0; i < 10; ++i) d.frameAt(std::fmod(i * 5.17, dur), f);
    std::printf("10 random keyframe seeks: %.1f ms each\n", ms(t0) / 10);
    // Correctness: the 40th frame reached by sequential playback equals the same frame reached by a direct seek.
    {
        editroom::Decoder seq, jump;
        seq.open(path, nullptr, hardware, nullptr);
        jump.open(path, nullptr, hardware, nullptr);
        seq.setMaxWidth(480);
        jump.setMaxWidth(480);
        editroom::Frame a, b;
        double start = (std::min)(dur * 0.4, (std::max)(0.0, dur - 3));
        for (int i = 0; i <= 40; ++i) seq.frameAt(start + i / fps, a);
        jump.frameAt(start + 40 / fps, b);
        long long diff = 0;
        if (a.rgba.size() == b.rgba.size())
            for (size_t i = 0; i < a.rgba.size(); ++i) diff += std::abs((int)a.rgba[i] - (int)b.rgba[i]);
        std::printf("sequential vs seek: %s (sum abs diff %lld)\n", a.rgba.size() == b.rgba.size() && diff == 0 ? "identical" : "DIFFERENT", diff);
    }
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.size() >= 2 && args[0] == "--bench") return benchMedia(args[1], args.size() >= 3 && args[2] == "hw");
    if (!args.empty() && args[0] == "--mcp") {
        editroom::History history;
        editroom::mcpBridge(history);
        return 0;
    }
#ifdef _WIN32
    SetCurrentProcessExplicitAppUserModelID(L"Editroom.Editroom");  // taskbar groups under our own icon
#endif
    QApplication app(argc, argv);
    {
        QIcon appIcon;
        for (int s : {16, 24, 32, 48, 64, 128, 256}) appIcon.addFile(QString(":/icons/editroom-%1.png").arg(s), QSize(s, s));
        app.setWindowIcon(appIcon);
    }
    QCoreApplication::setApplicationName("Editroom");
    QCoreApplication::setOrganizationName("Editroom");
    QCoreApplication::setApplicationVersion("1.2.6");
    app.installEventFilter(new editroom::PopupStyler(&app));
    editroom::applyTheme(editroom::AppSettings::instance().theme);

    editroom::MainWindow window;
    window.show();

    QString applyPath, screenshot, dialog, dialogPath, exportPath;
    QStringList media;
    bool smoke = false, demo = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--smoke") smoke = true;
        else if (a == "--demo") demo = true;
        else if (a == "--apply-answer" && i + 1 < args.size()) applyPath = QString::fromStdString(args[++i]);
        else if (a == "--export" && i + 1 < args.size()) exportPath = QString::fromStdString(args[++i]);
        else if (a == "--dialog" && i + 2 < args.size()) {
            dialog = QString::fromStdString(args[++i]);
            dialogPath = QString::fromStdString(args[++i]);
        } else if (a == "--screenshot" && i + 1 < args.size()) screenshot = QString::fromStdString(args[++i]);
        else if (a.size() > 5 && a.substr(a.size() - 5) == ".room") window.openProject(QString::fromStdString(a));
        else if (a.rfind("--", 0) != 0 && std::filesystem::exists(a)) media << QString::fromStdString(a);
    }
    if (!media.isEmpty()) window.importPaths(media);
    if (demo) window.loadDemo();
    if (!applyPath.isEmpty()) {
        int n = window.applyAnswerFile(applyPath);
        return n;
    }
    if (!exportPath.isEmpty()) QTimer::singleShot(500, &app, [&] { window.exportQuick(exportPath); });
    if (!dialog.isEmpty()) QTimer::singleShot(500, &app, [&] { window.screenshotDialog(dialog, dialogPath); });
    if (smoke) QTimer::singleShot(300, &app, [] { QCoreApplication::exit(0); });
    if (!screenshot.isEmpty())
        QTimer::singleShot(1500, &app, [&] {
            window.saveScreenshot(screenshot);
            QCoreApplication::exit(0);
        });
    return app.exec();
}
