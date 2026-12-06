#pragma once

#include "core/Project.h"

#include <string>

namespace editroom {

std::string cacheDir(const char* folder);
void saveSettings(const std::string& json);
std::string loadSettings();
bool checkUpdate(std::string* message);
std::string upscaleNote();
std::string voiceIsolationNote();
std::string visionGapNote();

}  // namespace editroom
