#include "Flight.h"
#include "JsonUtil.h"
#include <sstream>
#include <vector>
#include <ctime>
#include <iomanip>
#include <cctype>

namespace {

std::string csvEscape(const std::string& field) {
    bool needsQuotes = false;
    for (char c : field) {
        if (c == ',' || c == '\"' || c == '\n' || c == '\r') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) return field;
    std::string out = "\"";
    for (char c : field) {
        if (c == '\"') out += "\"\"";
        else out += c;
    }
    out += "\"";
    return out;
}

std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> cols;
    std::string current;
    bool inQuotes = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (inQuotes) {
            if (c == '\"') {
                if (i + 1 < line.size() && line[i + 1] == '\"') {
                    current += '\"';
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                current += c;
            }
        } else {
            if (c == '\"') {
                inQuotes = true;
            } else if (c == ',') {
                cols.push_back(current);
                current.clear();
            } else if (c != '\r') {
                current += c;
            }
        }
    }
    cols.push_back(current);
    return cols;
}

} // namespace

Flight::Flight()
    : id(0),
      priority(PriorityLevel::NORMAL),
      status(FlightStatus::SCHEDULED),
      sequenceNumber(0) {}

Flight::Flight(int id,
               const std::string& flightNumber,
               const std::string& airline,
               const std::string& source,
               const std::string& destination,
               const std::string& departureTime,
               const std::string& arrivalTime,
               const std::string& aircraftType,
               PriorityLevel priority,
               FlightStatus status,
               long long sequenceNumber,
               const std::string& gate,
               const std::string& emergencyNote,
               const std::string& createdAt,
               const std::string& processedAt)
    : id(id),
      flightNumber(flightNumber),
      airline(airline),
      source(source),
      destination(destination),
      departureTime(departureTime),
      arrivalTime(arrivalTime),
      aircraftType(aircraftType),
      priority(priority),
      status(status),
      sequenceNumber(sequenceNumber),
      gate(gate),
      emergencyNote(emergencyNote),
      createdAt(createdAt.empty() ? currentTimestamp() : createdAt),
      processedAt(processedAt) {}

bool Flight::hasHigherPriorityThan(const Flight& other) const {
    if (getPriorityRank() != other.getPriorityRank()) {
        return getPriorityRank() < other.getPriorityRank();
    }
    return sequenceNumber < other.sequenceNumber;
}

std::string Flight::priorityToString(PriorityLevel p) {
    switch (p) {
        case PriorityLevel::EMERGENCY: return "EMERGENCY";
        case PriorityLevel::HIGH:      return "HIGH";
        case PriorityLevel::NORMAL:    return "NORMAL";
        default:                       return "NORMAL";
    }
}

bool Flight::parsePriority(const std::string& s, PriorityLevel& out) {
    std::string up = JsonUtil::toUpper(JsonUtil::trim(s));
    if (up == "EMERGENCY" || up == "1") { out = PriorityLevel::EMERGENCY; return true; }
    if (up == "HIGH" || up == "2")      { out = PriorityLevel::HIGH;      return true; }
    if (up == "NORMAL" || up == "3")    { out = PriorityLevel::NORMAL;    return true; }
    return false;
}

std::string Flight::statusToString(FlightStatus st) {
    switch (st) {
        case FlightStatus::SCHEDULED: return "SCHEDULED";
        case FlightStatus::WAITING:   return "WAITING";
        case FlightStatus::DEPARTED:  return "DEPARTED";
        case FlightStatus::CANCELLED: return "CANCELLED";
        default:                      return "SCHEDULED";
    }
}

bool Flight::parseStatus(const std::string& s, FlightStatus& out) {
    std::string up = JsonUtil::toUpper(JsonUtil::trim(s));
    if (up == "SCHEDULED") { out = FlightStatus::SCHEDULED; return true; }
    if (up == "WAITING")   { out = FlightStatus::WAITING;   return true; }
    if (up == "DEPARTED")  { out = FlightStatus::DEPARTED;  return true; }
    if (up == "CANCELLED" || up == "CANCELED") { out = FlightStatus::CANCELLED; return true; }
    return false;
}

bool Flight::isValidTimeFormat(const std::string& hhmm) {
    if (hhmm.size() != 5 || hhmm[2] != ':') return false;
    if (!std::isdigit(static_cast<unsigned char>(hhmm[0])) ||
        !std::isdigit(static_cast<unsigned char>(hhmm[1])) ||
        !std::isdigit(static_cast<unsigned char>(hhmm[3])) ||
        !std::isdigit(static_cast<unsigned char>(hhmm[4]))) {
        return false;
    }
    int hh = (hhmm[0] - '0') * 10 + (hhmm[1] - '0');
    int mm = (hhmm[3] - '0') * 10 + (hhmm[4] - '0');
    return hh >= 0 && hh <= 23 && mm >= 0 && mm <= 59;
}

std::string Flight::currentTimestamp() {
    std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
#ifdef _WIN32
    localtime_s(&tmBuf, &now);
#else
    localtime_r(&now, &tmBuf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

std::string Flight::toJson() const {
    std::ostringstream oss;
    oss << "{"
        << "\"id\":" << id << ","
        << "\"flightNumber\":" << JsonUtil::quote(flightNumber) << ","
        << "\"airline\":" << JsonUtil::quote(airline) << ","
        << "\"source\":" << JsonUtil::quote(source) << ","
        << "\"destination\":" << JsonUtil::quote(destination) << ","
        << "\"departureTime\":" << JsonUtil::quote(departureTime) << ","
        << "\"arrivalTime\":" << JsonUtil::quote(arrivalTime) << ","
        << "\"aircraftType\":" << JsonUtil::quote(aircraftType) << ","
        << "\"priority\":" << JsonUtil::quote(priorityToString(priority)) << ","
        << "\"priorityRank\":" << getPriorityRank() << ","
        << "\"status\":" << JsonUtil::quote(statusToString(status)) << ","
        << "\"sequenceNumber\":" << sequenceNumber << ","
        << "\"gate\":" << JsonUtil::quote(gate) << ","
        << "\"emergencyNote\":" << JsonUtil::quote(emergencyNote) << ","
        << "\"createdAt\":" << JsonUtil::quote(createdAt) << ","
        << "\"processedAt\":" << JsonUtil::quote(processedAt)
        << "}";
    return oss.str();
}

std::string Flight::toCsvLine() const {
    std::ostringstream oss;
    oss << id << ","
        << csvEscape(flightNumber) << ","
        << csvEscape(airline) << ","
        << csvEscape(source) << ","
        << csvEscape(destination) << ","
        << csvEscape(departureTime) << ","
        << csvEscape(arrivalTime) << ","
        << csvEscape(aircraftType) << ","
        << priorityToString(priority) << ","
        << statusToString(status) << ","
        << sequenceNumber << ","
        << csvEscape(gate) << ","
        << csvEscape(emergencyNote) << ","
        << csvEscape(createdAt) << ","
        << csvEscape(processedAt);
    return oss.str();
}

bool Flight::fromCsvLine(const std::string& line, Flight& outFlight) {
    std::string trimmed = JsonUtil::trim(line);
    if (trimmed.empty() || trimmed[0] == '#') return false;
    auto cols = splitCsvLine(trimmed);
    if (cols.size() < 11) return false;

    try {
        int id = std::stoi(cols[0]);
        PriorityLevel prio;
        if (!parsePriority(cols[8], prio)) return false;
        FlightStatus st;
        if (!parseStatus(cols[9], st)) return false;
        long long seq = std::stoll(cols[10]);

        std::string gate = cols.size() > 11 ? cols[11] : "";
        std::string note = cols.size() > 12 ? cols[12] : "";
        std::string created = cols.size() > 13 ? cols[13] : "";
        std::string processed = cols.size() > 14 ? cols[14] : "";

        outFlight = Flight(id, cols[1], cols[2], cols[3], cols[4],
                           cols[5], cols[6], cols[7], prio, st, seq,
                           gate, note, created, processed);
        return true;
    } catch (...) {
        return false;
    }
}

std::string HistoryRecord::toJson() const {
    std::ostringstream oss;
    oss << "{"
        << "\"recordType\":" << JsonUtil::quote(recordType) << ","
        << "\"eventTime\":" << JsonUtil::quote(eventTime) << ","
        << "\"remarks\":" << JsonUtil::quote(remarks) << ","
        << "\"flight\":" << flight.toJson()
        << "}";
    return oss.str();
}

std::string HistoryRecord::toCsvLine() const {
    std::ostringstream oss;
    oss << csvEscape(recordType) << ","
        << flight.getId() << ","
        << csvEscape(flight.getFlightNumber()) << ","
        << csvEscape(flight.getAirline()) << ","
        << csvEscape(flight.getSource()) << ","
        << csvEscape(flight.getDestination()) << ","
        << csvEscape(flight.getDepartureTime()) << ","
        << csvEscape(flight.getArrivalTime()) << ","
        << csvEscape(flight.getAircraftType()) << ","
        << Flight::priorityToString(flight.getPriority()) << ","
        << Flight::statusToString(flight.getStatus()) << ","
        << flight.getSequenceNumber() << ","
        << csvEscape(flight.getGate()) << ","
        << csvEscape(flight.getEmergencyNote()) << ","
        << csvEscape(eventTime) << ","
        << csvEscape(remarks);
    return oss.str();
}

bool HistoryRecord::fromCsvLine(const std::string& line, HistoryRecord& outRecord) {
    std::string trimmed = JsonUtil::trim(line);
    if (trimmed.empty() || trimmed[0] == '#') return false;
    auto cols = splitCsvLine(trimmed);
    if (cols.size() < 12) return false;
    try {
        std::string type = JsonUtil::toUpper(cols[0]);
        int id = std::stoi(cols[1]);
        PriorityLevel prio;
        if (!Flight::parsePriority(cols[9], prio)) return false;
        FlightStatus st;
        if (!Flight::parseStatus(cols[10], st)) return false;
        long long seq = std::stoll(cols[11]);

        std::string gate = cols.size() > 12 ? cols[12] : "";
        std::string note = cols.size() > 13 ? cols[13] : "";
        std::string evTime = cols.size() > 14 ? cols[14] : "";
        std::string rem = cols.size() > 15 ? cols[15] : "";

        outRecord.recordType = type;
        outRecord.flight = Flight(id, cols[2], cols[3], cols[4], cols[5],
                                  cols[6], cols[7], cols[8], prio, st, seq,
                                  gate, note, evTime, evTime);
        outRecord.eventTime = evTime;
        outRecord.remarks = rem;
        return true;
    } catch (...) {
        return false;
    }
}
