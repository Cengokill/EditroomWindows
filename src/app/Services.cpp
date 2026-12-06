#include "app/Services.h"

#include <filesystem>
#include <fstream>
#include <shlobj.h>
#include <windows.h>
#include <winhttp.h>

#pragma comment(lib, "winhttp.lib")

namespace editroom {

std::string cacheDir(const char* folder) {
    wchar_t path[MAX_PATH];
    SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path);
    std::filesystem::path dir = std::filesystem::path(path) / "Editroom" / folder;
    std::filesystem::create_directories(dir);
    return dir.string();
}

void saveSettings(const std::string& json) {
    std::ofstream out(std::filesystem::path(cacheDir("")) / "settings.json");
    out << json;
}

std::string loadSettings() {
    std::ifstream in(std::filesystem::path(cacheDir("")) / "settings.json");
    return std::string((std::istreambuf_iterator<char>(in)), {});
}

bool checkUpdate(std::string* message) {
    if (message) *message = "No Windows release feed is configured. The macOS Sparkle appcast is not used.";
    return false;
}

std::string upscaleNote() { return "Export upscale uses a spatial filter, not MetalFX."; }
std::string voiceIsolationNote() { return "Apple voice isolation is not available. The control stays hidden."; }
std::string visionGapNote() { return "Vision scene labels and aesthetic scores are not available. Music tempo and focus are measured locally."; }

}  // namespace editroom
