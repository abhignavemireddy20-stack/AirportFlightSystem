#ifndef AIRPORT_MANAGER_H
#define AIRPORT_MANAGER_H

#include "Flight.h"
#include "MinHeap.h"
#include "BinarySearchTree.h"
#include "PriorityQueue.h"
#include "FlightQueue.h"
#include "file_handler.h"
#include <vector>
#include <string>
#include <mutex>

struct OperationLogEntry {
    std::string timestamp;
    std::string structure;   // MinHeap, BST, PriorityQueue, FlightQueue, FileIO, System
    std::string operation;
    std::string details;
};

struct ApiResult {
    bool ok = false;
    int statusCode = 200;
    std::string jsonBody;
};

class AirportManager {
private:
    MinHeap minHeap;
    BinarySearchTree bst;
    PriorityQueue priorityQueue;
    FlightQueue departureQueue;

    FileHandler fileHandler;
    std::vector<HistoryRecord> history;
    std::vector<OperationLogEntry> operationLogs;

    int nextFlightId;
    long long nextSequence;
    int totalDepartureSlots;
    mutable std::mutex mtx;

    void logOperation(const std::string& structure, const std::string& operation, const std::string& details);
    void persistFlightsLocked();
    void addHistoryLocked(const std::string& recordType, const Flight& flight, const std::string& remarks);
    bool validateFlightInput(const std::string& flightNumber,
                             const std::string& airline,
                             const std::string& source,
                             const std::string& destination,
                             const std::string& departureTime,
                             const std::string& arrivalTime,
                             const std::string& aircraftType,
                             std::string& errorOut) const;
    bool hasDuplicateActiveFlightNumberLocked(const std::string& flightNumber, int excludeId = -1) const;
    void loadDataLocked();
    void rebuildActiveStructuresFromBSTLocked();

    static std::string errorJson(const std::string& message);
    static std::string successJson(const std::string& message, const std::string& extraFields = "");

public:
    AirportManager(const std::string& flightsPath = "data/flights.txt",
                   const std::string& historyPath = "data/flight_history.txt",
                   int departureSlots = 20);

    // Core Flight CRUD & Actions
    ApiResult addFlight(const std::string& flightNumber,
                        const std::string& airline,
                        const std::string& source,
                        const std::string& destination,
                        const std::string& departureTime,
                        const std::string& arrivalTime,
                        const std::string& aircraftType,
                        const std::string& priorityStr,
                        const std::string& statusStr,
                        const std::string& gate,
                        const std::string& emergencyNote);

    ApiResult updateFlight(int id,
                           const std::string& flightNumber,
                           const std::string& airline,
                           const std::string& source,
                           const std::string& destination,
                           const std::string& departureTime,
                           const std::string& arrivalTime,
                           const std::string& aircraftType,
                           const std::string& priorityStr,
                           const std::string& statusStr,
                           const std::string& gate,
                           const std::string& emergencyNote);

    ApiResult cancelFlight(int id, const std::string& reason = "");
    ApiResult markEmergency(int id, const std::string& note);
    ApiResult deleteFlight(int id, const std::string& sourceStructure = "BST");

    // Departure FIFO Queue Operations
    ApiResult enqueueDeparture(int id);
    ApiResult processNextDeparture();
    ApiResult getDepartureQueue() const;

    // Min-Heap Operations
    ApiResult getHeapSnapshot() const;
    ApiResult extractHighestPriorityFromHeap();
    ApiResult runHeapify();
    ApiResult removeFromHeap(int id);

    // Priority Queue Operations
    ApiResult getPriorityQueueSnapshot() const;
    ApiResult processNextFromPriorityQueue();

    // BST Operations
    ApiResult getBSTSnapshot() const;
    ApiResult searchBST(int id);

    // Query & Reporting APIs
    ApiResult getDashboard() const;
    ApiResult getFlights(const std::string& query,
                         const std::string& priorityFilter,
                         const std::string& statusFilter,
                         const std::string& airlineFilter,
                         const std::string& destinationFilter,
                         const std::string& timeFrom,
                         const std::string& timeTo,
                         const std::string& sortBy,
                         const std::string& sortDir) const;
    ApiResult getFlightById(int id);
    ApiResult getHistory(const std::string& typeFilter) const;
    ApiResult getReports() const;
    ApiResult getLogs() const;
};

#endif // AIRPORT_MANAGER_H
