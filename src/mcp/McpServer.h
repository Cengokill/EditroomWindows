#pragma once

#include "core/History.h"

#include <atomic>
#include <string>
#include <thread>

namespace editroom {

class McpServer {
public:
    bool start(History* history, std::string* error = nullptr);
    void stop();
    unsigned short port() const { return port_; }
    static std::string toolsList();
    static std::string handle(History& history, const std::string& body);

private:
    std::thread thread_;
    std::atomic<bool> stop_{false};
    unsigned short port_ = 0;
    History* history_ = nullptr;
};

std::string mcpBridge(History& history);

}  // namespace editroom
