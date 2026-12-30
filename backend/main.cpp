#include "AirportManager.h"
#include "HttpServer.h"
#include "JsonUtil.h"
#include <iostream>
#include <filesystem>
#include <cstdlib>

namespace {

bool parseInt(const std::string& s, int& out) {
    if (s.empty()) return false;
    try {
        size_t idx = 0;
        int val = std::stoi(s, &idx);
        if (idx != s.size()) return false;
        out = val;
        return true;
    } catch (...) {
        return false;
    }
}

std::string getField(const std::map<std::string, std::string>& obj, const std::string& key, const std::string& def = "") {
    auto it = obj.find(key);
    return (it != obj.end()) ? it->second : def;
}

HttpResponse toHttp(const ApiResult& r) {
    return HttpResponse::json(r.statusCode, r.jsonBody);
}

// Parse trailing integer ID from patterns like /api/flights/1003 or /api/flights/1003/cancel
bool extractIdSegment(const std::string& path, const std::string& prefix, int& outId, std::string& outSuffix) {
    if (path.rfind(prefix, 0) != 0) return false;
    std::string rest = path.substr(prefix.size());
    size_t slash = rest.find('/');
    std::string idPart = (slash == std::string::npos) ? rest : rest.substr(0, slash);
    outSuffix = (slash == std::string::npos) ? "" : rest.substr(slash);
    return parseInt(idPart, outId);
}

std::string resolveBasePath() {
    if (std::filesystem::exists("frontend/index.html") && std::filesystem::exists("data")) {
        return ".";
    }
    if (std::filesystem::exists("../frontend/index.html") && std::filesystem::exists("../data")) {
        return "..";
    }
    return ".";
}

} // namespace

int main(int argc, char* argv[]) {
    int port = 8080;
    if (const char* envPort = std::getenv("PORT")) {
        int parsed = 0;
        if (parseInt(envPort, parsed) && parsed > 0 && parsed < 65536) {
            port = parsed;
        }
    }
    if (argc > 1) {
        int parsed = 0;
        if (parseInt(argv[1], parsed) && parsed > 0 && parsed < 65536) {
            port = parsed;
        }
    }

    std::string base = resolveBasePath();
    std::string dataDir = base + "/data";
    if (const char* envDataDir = std::getenv("DATA_DIR")) {
        if (std::string(envDataDir).size() > 0) {
            dataDir = envDataDir;
        }
    }
    std::string flightsFile = dataDir + "/flights.txt";
    std::string historyFile = dataDir + "/flight_history.txt";
    std::string frontendDir = base + "/frontend";

    AirportManager manager(flightsFile, historyFile, 20);

    auto router = [&](const HttpRequest& req) -> HttpResponse {
        const std::string& m = req.method;
        const std::string& p = req.path;

        // Health / Ping
        if (m == "GET" && p == "/api/health") {
            return HttpResponse::json(200, "{\"ok\":true,\"status\":\"running\",\"backend\":\"C++17\"}");
        }

        // Dashboard
        if (m == "GET" && p == "/api/dashboard") {
            return toHttp(manager.getDashboard());
        }

        // Logs
        if (m == "GET" && p == "/api/logs") {
            return toHttp(manager.getLogs());
        }

        // Reports
        if (m == "GET" && p == "/api/reports") {
            return toHttp(manager.getReports());
        }

        // History
        if (m == "GET" && p == "/api/history") {
            return toHttp(manager.getHistory(req.getQuery("type", "ALL")));
        }

        // Flights collection
        if (p == "/api/flights") {
            if (m == "GET") {
                return toHttp(manager.getFlights(
                    req.getQuery("q"),
                    req.getQuery("priority"),
                    req.getQuery("status"),
                    req.getQuery("airline"),
                    req.getQuery("destination"),
                    req.getQuery("timeFrom"),
                    req.getQuery("timeTo"),
                    req.getQuery("sortBy", "id"),
                    req.getQuery("sortDir", "asc")
                ));
            }
            if (m == "POST") {
                try {
                    auto body = JsonUtil::parseObject(req.body);
                    return toHttp(manager.addFlight(
                        getField(body, "flightNumber"),
                        getField(body, "airline"),
                        getField(body, "source"),
                        getField(body, "destination"),
                        getField(body, "departureTime"),
                        getField(body, "arrivalTime"),
                        getField(body, "aircraftType"),
                        getField(body, "priority", "NORMAL"),
                        getField(body, "status", "SCHEDULED"),
                        getField(body, "gate"),
                        getField(body, "emergencyNote")
                    ));
                } catch (const std::exception& e) {
                    return HttpResponse::json(400, "{\"ok\":false,\"error\":" + JsonUtil::quote(std::string("Invalid JSON: ") + e.what()) + "}");
                }
            }
        }

        // Single Flight endpoints: /api/flights/:id[/action]
        int flightId = 0;
        std::string suffix;
        if (extractIdSegment(p, "/api/flights/", flightId, suffix)) {
            if (suffix.empty()) {
                if (m == "GET") return toHttp(manager.getFlightById(flightId));
                if (m == "PUT") {
                    try {
                        auto body = JsonUtil::parseObject(req.body);
                        return toHttp(manager.updateFlight(
                            flightId,
                            getField(body, "flightNumber"),
                            getField(body, "airline"),
                            getField(body, "source"),
                            getField(body, "destination"),
                            getField(body, "departureTime"),
                            getField(body, "arrivalTime"),
                            getField(body, "aircraftType"),
                            getField(body, "priority"),
                            getField(body, "status"),
                            getField(body, "gate"),
                            getField(body, "emergencyNote")
                        ));
                    } catch (const std::exception& e) {
                        return HttpResponse::json(400, "{\"ok\":false,\"error\":" + JsonUtil::quote(std::string("Invalid JSON: ") + e.what()) + "}");
                    }
                }
                if (m == "DELETE") return toHttp(manager.deleteFlight(flightId, "BST"));
            } else if (suffix == "/cancel" && m == "POST") {
                std::string reason;
                try {
                    if (!req.body.empty()) {
                        auto body = JsonUtil::parseObject(req.body);
                        reason = getField(body, "reason");
                    }
                } catch (...) {}
                return toHttp(manager.cancelFlight(flightId, reason));
            } else if (suffix == "/emergency" && m == "POST") {
                std::string note;
                try {
                    if (!req.body.empty()) {
                        auto body = JsonUtil::parseObject(req.body);
                        note = getField(body, "note");
                    }
                } catch (...) {}
                return toHttp(manager.markEmergency(flightId, note));
            }
        }

        // Departure FIFO Queue endpoints
        if (p == "/api/queue" && m == "GET") {
            return toHttp(manager.getDepartureQueue());
        }
        if (p == "/api/queue/enqueue" && m == "POST") {
            try {
                auto body = JsonUtil::parseObject(req.body);
                int id = 0;
                if (!parseInt(getField(body, "id"), id)) {
                    return HttpResponse::json(400, "{\"ok\":false,\"error\":\"Valid numeric flight 'id' is required.\"}");
                }
                return toHttp(manager.enqueueDeparture(id));
            } catch (const std::exception& e) {
                return HttpResponse::json(400, "{\"ok\":false,\"error\":" + JsonUtil::quote(std::string("Invalid JSON: ") + e.what()) + "}");
            }
        }
        if (p == "/api/queue/process" && m == "POST") {
            return toHttp(manager.processNextDeparture());
        }

        // Min-Heap endpoints
        if (p == "/api/heap" && m == "GET") {
            return toHttp(manager.getHeapSnapshot());
        }
        if (p == "/api/heap/extract" && m == "POST") {
            return toHttp(manager.extractHighestPriorityFromHeap());
        }
        if (p == "/api/heap/heapify" && m == "POST") {
            return toHttp(manager.runHeapify());
        }
        if (extractIdSegment(p, "/api/heap/", flightId, suffix) && suffix.empty() && m == "DELETE") {
            return toHttp(manager.removeFromHeap(flightId));
        }

        // Priority Queue endpoints
        if (p == "/api/priority-queue" && m == "GET") {
            return toHttp(manager.getPriorityQueueSnapshot());
        }
        if (p == "/api/priority-queue/process" && m == "POST") {
            return toHttp(manager.processNextFromPriorityQueue());
        }

        // Binary Search Tree endpoints
        if (p == "/api/bst" && m == "GET") {
            return toHttp(manager.getBSTSnapshot());
        }
        if (p == "/api/bst/search" && m == "GET") {
            int id = 0;
            if (!parseInt(req.getQuery("id"), id)) {
                return HttpResponse::json(400, "{\"ok\":false,\"error\":\"Valid numeric query parameter 'id' is required.\"}");
            }
            return toHttp(manager.searchBST(id));
        }
        if (extractIdSegment(p, "/api/bst/", flightId, suffix) && suffix.empty() && m == "DELETE") {
            return toHttp(manager.deleteFlight(flightId, "BST"));
        }

        return HttpResponse::json(404, "{\"ok\":false,\"error\":\"API endpoint not found: " + JsonUtil::escape(m + " " + p) + "\"}");
    };

    HttpServer server(router, frontendDir);
    if (!server.listen(port)) {
        return 1;
    }
    return 0;
}
