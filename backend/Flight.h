#ifndef FLIGHT_H
#define FLIGHT_H

#include <string>

enum class PriorityLevel {
    EMERGENCY = 1,
    HIGH = 2,
    NORMAL = 3
};

enum class FlightStatus {
    SCHEDULED,
    WAITING,
    DEPARTED,
    CANCELLED
};

class Flight {
private:
    int id;
    std::string flightNumber;
    std::string airline;
    std::string source;
    std::string destination;
    std::string departureTime;   // 24h HH:MM
    std::string arrivalTime;     // 24h HH:MM
    std::string aircraftType;
    PriorityLevel priority;
    FlightStatus status;
    long long sequenceNumber;    // Monotonic FIFO tie-breaker for equal priority
    std::string gate;
    std::string emergencyNote;
    std::string createdAt;
    std::string processedAt;

public:
    Flight();
    Flight(int id,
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
           const std::string& gate = "",
           const std::string& emergencyNote = "",
           const std::string& createdAt = "",
           const std::string& processedAt = "");

    // Getters
    int getId() const { return id; }
    const std::string& getFlightNumber() const { return flightNumber; }
    const std::string& getAirline() const { return airline; }
    const std::string& getSource() const { return source; }
    const std::string& getDestination() const { return destination; }
    const std::string& getDepartureTime() const { return departureTime; }
    const std::string& getArrivalTime() const { return arrivalTime; }
    const std::string& getAircraftType() const { return aircraftType; }
    PriorityLevel getPriority() const { return priority; }
    int getPriorityRank() const { return static_cast<int>(priority); }
    FlightStatus getStatus() const { return status; }
    long long getSequenceNumber() const { return sequenceNumber; }
    const std::string& getGate() const { return gate; }
    const std::string& getEmergencyNote() const { return emergencyNote; }
    const std::string& getCreatedAt() const { return createdAt; }
    const std::string& getProcessedAt() const { return processedAt; }

    // Setters
    void setId(int value) { id = value; }
    void setFlightNumber(const std::string& value) { flightNumber = value; }
    void setAirline(const std::string& value) { airline = value; }
    void setSource(const std::string& value) { source = value; }
    void setDestination(const std::string& value) { destination = value; }
    void setDepartureTime(const std::string& value) { departureTime = value; }
    void setArrivalTime(const std::string& value) { arrivalTime = value; }
    void setAircraftType(const std::string& value) { aircraftType = value; }
    void setPriority(PriorityLevel value) { priority = value; }
    void setStatus(FlightStatus value) { status = value; }
    void setSequenceNumber(long long value) { sequenceNumber = value; }
    void setGate(const std::string& value) { gate = value; }
    void setEmergencyNote(const std::string& value) { emergencyNote = value; }
    void setCreatedAt(const std::string& value) { createdAt = value; }
    void setProcessedAt(const std::string& value) { processedAt = value; }

    // Priority comparison: returns true if *this should be processed BEFORE other
    // Lower priority rank = higher urgency (1=EMERGENCY < 2=HIGH < 3=NORMAL).
    // Equal priority preserves FIFO scheduling order via sequenceNumber.
    bool hasHigherPriorityThan(const Flight& other) const;

    // Helpers
    bool isActive() const {
        return status == FlightStatus::SCHEDULED || status == FlightStatus::WAITING;
    }

    std::string toJson() const;
    std::string toCsvLine() const;
    static bool fromCsvLine(const std::string& line, Flight& outFlight);

    static std::string priorityToString(PriorityLevel p);
    static bool parsePriority(const std::string& s, PriorityLevel& out);
    static std::string statusToString(FlightStatus st);
    static bool parseStatus(const std::string& s, FlightStatus& out);
    static bool isValidTimeFormat(const std::string& hhmm);
    static std::string currentTimestamp();
};

struct HistoryRecord {
    std::string recordType;   // DEPARTED, CANCELLED, EMERGENCY
    Flight flight;
    std::string eventTime;
    std::string remarks;

    std::string toJson() const;
    std::string toCsvLine() const;
    static bool fromCsvLine(const std::string& line, HistoryRecord& outRecord);
};

#endif // FLIGHT_H
