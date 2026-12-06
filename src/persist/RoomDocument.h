#pragma once

#include "core/Project.h"

#include <string>

namespace editroom {

SavedDocument readRoom(const std::string& json);
std::string writeRoom(const SavedDocument& doc);
void saveRoomFile(const std::string& path, const SavedDocument& doc);
SavedDocument loadRoomFile(const std::string& path);

}  // namespace editroom
