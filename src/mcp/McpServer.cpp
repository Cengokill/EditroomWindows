#include "mcp/McpServer.h"

#include "third_party/nlohmann/json.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <iostream>
#include <sstream>

#pragma comment(lib, "ws2_32.lib")

namespace editroom {
namespace {

nlohmann::json tool(const char* name, const char* description) {
    return {{"name", name}, {"description", description}, {"inputSchema", {{"type", "object"}, {"properties", nlohmann::json::object()}}}};
}

}  // namespace

std::string McpServer::toolsList() {
    nlohmann::json tools = nlohmann::json::array({
        tool("get_project", "The sequence, tracks and clips."),
        tool("list_media", "Library items."),
        tool("add_title", "Add a text title."),
        tool("add_solid", "Add a solid."),
        tool("split_clip", "Split a clip."),
        tool("delete_clips", "Delete clips."),
        tool("playback", "Play, pause or seek."),
        tool("history", "Undo or redo."),
        tool("set_grade", "Color grade."),
        tool("export", "Export the cut."),
    });
    return tools.dump();
}

std::string McpServer::handle(History& history, const std::string& body) {
    auto msg = nlohmann::json::parse(body, nullptr, false);
    if (msg.is_discarded()) return "{\"error\":\"invalid json\"}";
    std::string method = msg.value("method", "");
    auto id = msg.contains("id") ? msg["id"] : nullptr;
    nlohmann::json result;
    if (method == "initialize") result = {{"protocolVersion", "2024-11-05"}, {"serverInfo", {{"name", "Editroom"}, {"version", "1.2.6"}}}};
    else if (method == "tools/list") result = {{"tools", nlohmann::json::parse(toolsList())}};
    else if (method == "tools/call") {
        auto params = msg.value("params", nlohmann::json::object());
        std::string name = params.value("name", "");
        auto args = params.value("arguments", nlohmann::json::object());
        if (name == "add_title") {
            history.mutate([&](Project& p) {
                Clip clip;
                clip.trackID = p.videoTracks.back().id;
                clip.kind = ClipKind::text;
                clip.start = args.value("start", 0.0);
                clip.duration = args.value("duration", 3.0);
                clip.text.string = args.value("text", "Text");
                p.placeClip(clip);
            });
            result = {{"content", {{{"type", "text"}, {"text", "Added a title."}}}}};
        } else if (name == "get_project") {
            result = {{"content", {{{"type", "text"}, {"text", "clips=" + std::to_string(history.current().clips.size())}}}}};
        } else if (name == "history") {
            std::string action = args.value("action", "");
            bool ok = action == "undo" ? history.undo() : history.redo();
            result = {{"content", {{{"type", "text"}, {"text", ok ? "ok" : "nothing to do"}}}}};
        } else {
            result = {{"content", {{{"type", "text"}, {"text", "tool is not available yet"}}}}, {"isError", true}};
        }
    } else result = nlohmann::json::object();
    nlohmann::json reply{{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
    return reply.dump();
}

bool McpServer::start(History* history, std::string* error) {
    history_ = history;
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        if (error) *error = "winsock";
        return false;
    }
    SOCKET listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(47920);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    int reuse = 1;
    setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, (char*)&reuse, sizeof(reuse));
    if (bind(listenSock, (sockaddr*)&addr, sizeof(addr)) != 0) {
        addr.sin_port = 0;
        if (bind(listenSock, (sockaddr*)&addr, sizeof(addr)) != 0) {
            closesocket(listenSock);
            if (error) *error = "could not listen";
            return false;
        }
    }
    sockaddr_in actual{};
    int len = sizeof(actual);
    getsockname(listenSock, (sockaddr*)&actual, &len);
    port_ = ntohs(actual.sin_port);
    listen(listenSock, 4);
    stop_ = false;
    thread_ = std::thread([this, listenSock] {
        while (!stop_) {
            fd_set set;
            FD_ZERO(&set);
            FD_SET(listenSock, &set);
            timeval tv{0, 200000};
            if (select(0, &set, nullptr, nullptr, &tv) <= 0) continue;
            SOCKET client = accept(listenSock, nullptr, nullptr);
            if (client == INVALID_SOCKET) continue;
            std::string request;
            char buf[4096];
            int n = recv(client, buf, sizeof(buf), 0);
            if (n > 0) request.append(buf, buf + n);
            auto bodyPos = request.find("\r\n\r\n");
            std::string body = bodyPos == std::string::npos ? request : request.substr(bodyPos + 4);
            std::string reply = history_ ? handle(*history_, body) : "{}";
            std::ostringstream http;
            http << "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " << reply.size() << "\r\n\r\n" << reply;
            auto text = http.str();
            send(client, text.data(), (int)text.size(), 0);
            closesocket(client);
        }
        closesocket(listenSock);
    });
    return true;
}

void McpServer::stop() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
}

std::string mcpBridge(History& history) {
    std::string line, out;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        out += McpServer::handle(history, line);
        out += "\n";
        std::cout << out;
        std::cout.flush();
        out.clear();
    }
    return {};
}

}  // namespace editroom
