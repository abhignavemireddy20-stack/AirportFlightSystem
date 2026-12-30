#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include "JsonUtil.h"
#include <string>
#include <map>
#include <functional>
#include <sstream>
#include <fstream>
#include <thread>
#include <iostream>
#include <vector>
#include <cstring>
#include <filesystem>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  using SocketHandle = SOCKET;
  static const SocketHandle INVALID_SOCK = INVALID_SOCKET;
  inline void closeSocket(SocketHandle s) { closesocket(s); }
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  #include <csignal>
  using SocketHandle = int;
  static const SocketHandle INVALID_SOCK = -1;
  inline void closeSocket(SocketHandle s) { close(s); }
#endif

struct HttpRequest {
    std::string method;
    std::string path;
    std::string rawQuery;
    std::map<std::string, std::string> queryParams;
    std::map<std::string, std::string> headers;
    std::string body;

    std::string getQuery(const std::string& key, const std::string& defaultVal = "") const {
        auto it = queryParams.find(key);
        return (it != queryParams.end()) ? it->second : defaultVal;
    }
};

struct HttpResponse {
    int statusCode = 200;
    std::string contentType = "application/json; charset=utf-8";
    std::string body;

    static HttpResponse json(int code, const std::string& jsonBody) {
        return {code, "application/json; charset=utf-8", jsonBody};
    }

    static HttpResponse text(int code, const std::string& bodyText, const std::string& mime = "text/plain; charset=utf-8") {
        return {code, mime, bodyText};
    }
};

using RouteHandler = std::function<HttpResponse(const HttpRequest&)>;

class HttpServer {
private:
    RouteHandler apiHandler;
    std::string staticDir;

    static std::string statusReason(int code) {
        switch (code) {
            case 200: return "OK";
            case 201: return "Created";
            case 204: return "No Content";
            case 400: return "Bad Request";
            case 404: return "Not Found";
            case 405: return "Method Not Allowed";
            case 409: return "Conflict";
            case 500: return "Internal Server Error";
            default:  return "OK";
        }
    }

    static std::string getMimeType(const std::string& filePath) {
        std::string lower = JsonUtil::toLower(filePath);
        auto endsWith = [&](const std::string& ext) {
            return lower.size() >= ext.size() &&
                   lower.compare(lower.size() - ext.size(), ext.size(), ext) == 0;
        };
        if (endsWith(".html") || endsWith(".htm")) return "text/html; charset=utf-8";
        if (endsWith(".css"))  return "text/css; charset=utf-8";
        if (endsWith(".js"))   return "application/javascript; charset=utf-8";
        if (endsWith(".json")) return "application/json; charset=utf-8";
        if (endsWith(".svg"))  return "image/svg+xml";
        if (endsWith(".png"))  return "image/png";
        if (endsWith(".jpg") || endsWith(".jpeg")) return "image/jpeg";
        if (endsWith(".ico"))  return "image/x-icon";
        if (endsWith(".csv"))  return "text/csv; charset=utf-8";
        return "application/octet-stream";
    }

    static std::map<std::string, std::string> parseQueryString(const std::string& qs) {
        std::map<std::string, std::string> params;
        std::istringstream iss(qs);
        std::string pair;
        while (std::getline(iss, pair, '&')) {
            if (pair.empty()) continue;
            size_t eq = pair.find('=');
            if (eq == std::string::npos) {
                params[JsonUtil::urlDecode(pair)] = "";
            } else {
                std::string k = JsonUtil::urlDecode(pair.substr(0, eq));
                std::string v = JsonUtil::urlDecode(pair.substr(eq + 1));
                params[k] = v;
            }
        }
        return params;
    }

    HttpResponse serveStaticFile(const std::string& urlPath) const {
        if (staticDir.empty()) {
            return HttpResponse::json(404, "{\"ok\":false,\"error\":\"Static directory not configured\"}");
        }
        std::string rel = urlPath;
        if (rel == "/" || rel.empty()) rel = "/index.html";

        // Prevent directory traversal attacks
        if (rel.find("..") != std::string::npos || rel.find('\\') != std::string::npos) {
            return HttpResponse::text(403, "Forbidden");
        }
        if (!rel.empty() && rel[0] == '/') rel = rel.substr(1);

        std::filesystem::path fullPath = std::filesystem::path(staticDir) / rel;
        if (!std::filesystem::exists(fullPath) || std::filesystem::is_directory(fullPath)) {
            return HttpResponse::text(404, "File not found: " + rel);
        }

        std::ifstream fin(fullPath, std::ios::binary);
        if (!fin.is_open()) {
            return HttpResponse::text(500, "Failed to open file");
        }
        std::ostringstream oss;
        oss << fin.rdbuf();
        return {200, getMimeType(fullPath.string()), oss.str()};
    }

    static bool sendAll(SocketHandle sock, const std::string& data) {
        size_t totalSent = 0;
        while (totalSent < data.size()) {
            int sent = send(sock, data.data() + totalSent,
                            static_cast<int>(data.size() - totalSent), 0);
            if (sent <= 0) return false;
            totalSent += static_cast<size_t>(sent);
        }
        return true;
    }

    void handleClient(SocketHandle clientSock) const {
        std::string buffer;
        buffer.reserve(4096);
        char temp[4096];

        size_t headerEnd = std::string::npos;
        while ((headerEnd = buffer.find("\r\n\r\n")) == std::string::npos) {
            int bytes = recv(clientSock, temp, sizeof(temp), 0);
            if (bytes <= 0) {
                closeSocket(clientSock);
                return;
            }
            buffer.append(temp, bytes);
            if (buffer.size() > 1024 * 1024) { // 1 MB guard
                closeSocket(clientSock);
                return;
            }
        }

        std::string headerPart = buffer.substr(0, headerEnd);
        std::string bodyPart = buffer.substr(headerEnd + 4);

        HttpRequest req;
        std::istringstream headerStream(headerPart);
        std::string requestLine;
        std::getline(headerStream, requestLine);
        if (!requestLine.empty() && requestLine.back() == '\r') requestLine.pop_back();

        std::istringstream rlStream(requestLine);
        std::string target;
        rlStream >> req.method >> target;

        if (req.method.empty() || target.empty()) {
            closeSocket(clientSock);
            return;
        }

        size_t qPos = target.find('?');
        if (qPos != std::string::npos) {
            req.path = target.substr(0, qPos);
            req.rawQuery = target.substr(qPos + 1);
            req.queryParams = parseQueryString(req.rawQuery);
        } else {
            req.path = target;
        }

        std::string line;
        size_t contentLength = 0;
        while (std::getline(headerStream, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t colon = line.find(':');
            if (colon == std::string::npos) continue;
            std::string key = JsonUtil::toLower(JsonUtil::trim(line.substr(0, colon)));
            std::string val = JsonUtil::trim(line.substr(colon + 1));
            req.headers[key] = val;
            if (key == "content-length") {
                try { contentLength = static_cast<size_t>(std::stoul(val)); } catch (...) { contentLength = 0; }
            }
        }

        if (contentLength > 2 * 1024 * 1024) {
            closeSocket(clientSock);
            return;
        }

        while (bodyPart.size() < contentLength) {
            int bytes = recv(clientSock, temp, sizeof(temp), 0);
            if (bytes <= 0) break;
            bodyPart.append(temp, bytes);
        }
        if (bodyPart.size() > contentLength) {
            bodyPart.resize(contentLength);
        }
        req.body = bodyPart;

        HttpResponse resp;
        if (req.method == "OPTIONS") {
            resp = {204, "text/plain", ""};
        } else if (req.path.rfind("/api/", 0) == 0 || req.path == "/api") {
            try {
                resp = apiHandler(req);
            } catch (const std::exception& e) {
                resp = HttpResponse::json(500, "{\"ok\":false,\"error\":" + JsonUtil::quote(std::string("Server error: ") + e.what()) + "}");
            }
        } else {
            resp = serveStaticFile(req.path);
        }

        std::ostringstream rawResp;
        rawResp << "HTTP/1.1 " << resp.statusCode << " " << statusReason(resp.statusCode) << "\r\n"
                << "Content-Type: " << resp.contentType << "\r\n"
                << "Content-Length: " << resp.body.size() << "\r\n"
                << "Access-Control-Allow-Origin: *\r\n"
                << "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n"
                << "Access-Control-Allow-Headers: Content-Type, Authorization\r\n"
                << "Cache-Control: no-store\r\n"
                << "Connection: close\r\n"
                << "\r\n"
                << resp.body;

        sendAll(clientSock, rawResp.str());
        closeSocket(clientSock);
    }

public:
    HttpServer(RouteHandler handler, const std::string& staticDirectory)
        : apiHandler(std::move(handler)), staticDir(staticDirectory) {}

    bool listen(int port) const {
#ifdef _WIN32
        WSADATA wsaData;
        if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
            std::cerr << "[HttpServer] WSAStartup failed.\n";
            return false;
        }
#else
        std::signal(SIGPIPE, SIG_IGN);
#endif

        SocketHandle serverSock = socket(AF_INET, SOCK_STREAM, 0);
        if (serverSock == INVALID_SOCK) {
            std::cerr << "[HttpServer] Failed to create socket.\n";
            return false;
        }

        int opt = 1;
        setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(static_cast<unsigned short>(port));

        if (bind(serverSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            std::cerr << "[HttpServer] Failed to bind port " << port << ".\n";
            closeSocket(serverSock);
            return false;
        }

        if (::listen(serverSock, 64) != 0) {
            std::cerr << "[HttpServer] Failed to listen on port " << port << ".\n";
            closeSocket(serverSock);
            return false;
        }

        std::cout << "==========================================================\n";
        std::cout << "  Airport Flight Scheduling & Management System (C++17)\n";
        std::cout << "  REST API & Dashboard running at: http://localhost:" << port << "\n";
        std::cout << "  Data Structures: MinHeap | BST | PriorityQueue | Queue\n";
        std::cout << "  Static frontend: " << staticDir << "\n";
        std::cout << "==========================================================\n";
        std::cout << std::flush;

        while (true) {
            sockaddr_in clientAddr{};
#ifdef _WIN32
            int clientLen = sizeof(clientAddr);
#else
            socklen_t clientLen = sizeof(clientAddr);
#endif
            SocketHandle clientSock = accept(serverSock, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);
            if (clientSock == INVALID_SOCK) {
                continue;
            }
            std::thread([this, clientSock]() {
                this->handleClient(clientSock);
            }).detach();
        }

        closeSocket(serverSock);
#ifdef _WIN32
        WSACleanup();
#endif
        return true;
    }
};

#endif // HTTP_SERVER_H
