#include "AirportManager.h"
#include "JsonUtil.h"
#include <algorithm>
#include <sstream>
#include <map>

AirportManager::AirportManager(const std::string& flightsPath,
                               const std::string& historyPath,
                               int departureSlots)
    : fileHandler(flightsPath, historyPath),
      nextFlightId(1001),
      nextSequence(1),
      totalDepartureSlots(departureSlots) {
    std::lock_guard<std::mutex> lock(mtx);
    loadDataLocked();
}

std::string AirportManager::errorJson(const std::string& message) {
    return "{\"ok\":false,\"error\":" + JsonUtil::quote(message) + "}";
}

std::string AirportManager::successJson(const std::string& message, const std::string& extraFields) {
    std::ostringstream oss;
    oss << "{\"ok\":true,\"message\":" << JsonUtil::quote(message);
    if (!extraFields.empty()) {
        oss << "," << extraFields;
    }
    oss << "}";
    return oss.str();
}

void AirportManager::logOperation(const std::string& structure,
                                  const std::string& operation,
                                  const std::string& details) {
    OperationLogEntry entry;
    entry.timestamp = Flight::currentTimestamp();
    entry.structure = structure;
    entry.operation = operation;
    entry.details = details;
    operationLogs.insert(operationLogs.begin(), entry);
    if (operationLogs.size() > 50) {
        operationLogs.pop_back();
    }
}

void AirportManager::persistFlightsLocked() {
    // Save in BST preorder so restarting restores the exact same BST topology
    auto flights = bst.preorder();
    if (!fileHandler.saveFlights(flights)) {
        logOperation("FileIO", "saveFlights", "Warning: failed to write flights file");
    }
}

void AirportManager::addHistoryLocked(const std::string& recordType,
                                      const Flight& flight,
                                      const std::string& remarks) {
    HistoryRecord rec;
    rec.recordType = recordType;
    rec.flight = flight;
    rec.eventTime = Flight::currentTimestamp();
    rec.remarks = remarks;
    history.push_back(rec);
    fileHandler.appendHistoryRecord(rec);
}

bool AirportManager::validateFlightInput(const std::string& flightNumber,
                                         const std::string& airline,
                                         const std::string& source,
                                         const std::string& destination,
                                         const std::string& departureTime,
                                         const std::string& arrivalTime,
                                         const std::string& aircraftType,
                                         std::string& errorOut) const {
    if (JsonUtil::trim(flightNumber).empty()) {
        errorOut = "Flight Number is required.";
        return false;
    }
    if (JsonUtil::trim(flightNumber).size() < 2 || JsonUtil::trim(flightNumber).size() > 16) {
        errorOut = "Flight Number must be between 2 and 16 characters.";
        return false;
    }
    if (JsonUtil::trim(airline).empty()) {
        errorOut = "Airline Name is required.";
        return false;
    }
    std::string src = JsonUtil::toUpper(JsonUtil::trim(source));
    std::string dst = JsonUtil::toUpper(JsonUtil::trim(destination));
    if (src.size() < 3 || src.size() > 5) {
        errorOut = "Source Airport code must be 3 to 5 characters (e.g., DEL).";
        return false;
    }
    if (dst.size() < 3 || dst.size() > 5) {
        errorOut = "Destination Airport code must be 3 to 5 characters (e.g., LHR).";
        return false;
    }
    if (src == dst) {
        errorOut = "Source and Destination airports cannot be the same.";
        return false;
    }
    if (!Flight::isValidTimeFormat(JsonUtil::trim(departureTime))) {
        errorOut = "Departure Time must be in valid 24-hour HH:MM format (e.g., 14:30).";
        return false;
    }
    if (!Flight::isValidTimeFormat(JsonUtil::trim(arrivalTime))) {
        errorOut = "Arrival Time must be in valid 24-hour HH:MM format (e.g., 18:45).";
        return false;
    }
    if (JsonUtil::trim(aircraftType).empty()) {
        errorOut = "Aircraft Type is required.";
        return false;
    }
    return true;
}

bool AirportManager::hasDuplicateActiveFlightNumberLocked(const std::string& flightNumber, int excludeId) const {
    std::string target = JsonUtil::toUpper(JsonUtil::trim(flightNumber));
    auto all = bst.inorder();
    for (const auto& f : all) {
        if (f.getId() == excludeId) continue;
        if (f.isActive() && JsonUtil::toUpper(f.getFlightNumber()) == target) {
            return true;
        }
    }
    return false;
}

void AirportManager::loadDataLocked() {
    bst.clear();
    minHeap.clear();
    priorityQueue.clear();
    departureQueue.clear();
    history.clear();

    auto loadedFlights = fileHandler.loadFlights();
    int maxId = 1000;
    long long maxSeq = 0;

    std::vector<Flight> waitingFlights;

    for (const auto& f : loadedFlights) {
        if (bst.insert(f)) {
            if (f.getId() > maxId) maxId = f.getId();
            if (f.getSequenceNumber() > maxSeq) maxSeq = f.getSequenceNumber();
            if (f.isActive()) {
                minHeap.insert(f);
                priorityQueue.enqueue(f);
            }
            if (f.getStatus() == FlightStatus::WAITING) {
                waitingFlights.push_back(f);
            }
        }
    }

    // Preserve FIFO scheduling order when reloading waiting flights into Departure Queue
    std::sort(waitingFlights.begin(), waitingFlights.end(),
              [](const Flight& a, const Flight& b) {
                  return a.getSequenceNumber() < b.getSequenceNumber();
              });
    for (const auto& wf : waitingFlights) {
        departureQueue.enqueue(wf);
    }

    history = fileHandler.loadHistory();
    for (const auto& rec : history) {
        if (rec.flight.getId() > maxId) maxId = rec.flight.getId();
        if (rec.flight.getSequenceNumber() > maxSeq) maxSeq = rec.flight.getSequenceNumber();
    }

    nextFlightId = maxId + 1;
    nextSequence = maxSeq + 1;

    std::ostringstream oss;
    oss << "Loaded " << bst.size() << " flights (BST=" << bst.size()
        << ", MinHeap=" << minHeap.size()
        << ", PriorityQueue=" << priorityQueue.size()
        << ", DepartureQueue=" << departureQueue.size()
        << ", History=" << history.size() << ")";
    logOperation("System", "startup", oss.str());
}

void AirportManager::rebuildActiveStructuresFromBSTLocked() {
    minHeap.clear();
    priorityQueue.clear();
    auto all = bst.inorder();
    for (const auto& f : all) {
        if (f.isActive()) {
            minHeap.insert(f);
            priorityQueue.enqueue(f);
        }
    }
}

ApiResult AirportManager::addFlight(const std::string& flightNumber,
                                    const std::string& airline,
                                    const std::string& source,
                                    const std::string& destination,
                                    const std::string& departureTime,
                                    const std::string& arrivalTime,
                                    const std::string& aircraftType,
                                    const std::string& priorityStr,
                                    const std::string& statusStr,
                                    const std::string& gate,
                                    const std::string& emergencyNote) {
    std::lock_guard<std::mutex> lock(mtx);

    std::string err;
    if (!validateFlightInput(flightNumber, airline, source, destination,
                             departureTime, arrivalTime, aircraftType, err)) {
        return {false, 400, errorJson(err)};
    }

    PriorityLevel prio = PriorityLevel::NORMAL;
    if (!priorityStr.empty() && !Flight::parsePriority(priorityStr, prio)) {
        return {false, 400, errorJson("Invalid Priority Level. Use NORMAL, HIGH, or EMERGENCY.")};
    }

    FlightStatus st = FlightStatus::SCHEDULED;
    if (!statusStr.empty() && !Flight::parseStatus(statusStr, st)) {
        return {false, 400, errorJson("Invalid Flight Status. Use SCHEDULED, WAITING, DEPARTED, or CANCELLED.")};
    }

    std::string cleanNo = JsonUtil::toUpper(JsonUtil::trim(flightNumber));
    if (st == FlightStatus::SCHEDULED || st == FlightStatus::WAITING) {
        if (hasDuplicateActiveFlightNumberLocked(cleanNo)) {
            return {false, 409, errorJson("An active flight with number '" + cleanNo + "' already exists.")};
        }
    }

    int assignedId = nextFlightId++;
    while (bst.contains(assignedId)) {
        assignedId = nextFlightId++;
    }
    long long seq = nextSequence++;

    std::string cleanGate = JsonUtil::toUpper(JsonUtil::trim(gate));
    if (cleanGate.empty()) {
        cleanGate = (prio == PriorityLevel::EMERGENCY) ? "EM-1" : "A" + std::to_string((assignedId % 6) + 1);
    }

    Flight flight(assignedId,
                  cleanNo,
                  JsonUtil::trim(airline),
                  JsonUtil::toUpper(JsonUtil::trim(source)),
                  JsonUtil::toUpper(JsonUtil::trim(destination)),
                  JsonUtil::trim(departureTime),
                  JsonUtil::trim(arrivalTime),
                  JsonUtil::trim(aircraftType),
                  prio,
                  st,
                  seq,
                  cleanGate,
                  JsonUtil::trim(emergencyNote),
                  Flight::currentTimestamp(),
                  (st == FlightStatus::DEPARTED || st == FlightStatus::CANCELLED) ? Flight::currentTimestamp() : "");

    if (!bst.insert(flight)) {
        return {false, 409, errorJson("Duplicate Flight ID detected in BST.")};
    }
    logOperation("BST", "insert", "Inserted Flight ID " + std::to_string(assignedId) + " (" + cleanNo + ")");

    if (flight.isActive()) {
        minHeap.insert(flight);
        logOperation("MinHeap", "insert", "Inserted " + cleanNo + " [Priority=" + Flight::priorityToString(prio) + ", Seq=" + std::to_string(seq) + "]");

        priorityQueue.enqueue(flight);
        logOperation("PriorityQueue", "enqueue", "Enqueued " + cleanNo + " (FIFO tie-break seq=" + std::to_string(seq) + ")");
    }

    if (st == FlightStatus::WAITING) {
        departureQueue.enqueue(flight);
        logOperation("FlightQueue", "enqueue", "Added " + cleanNo + " to rear of departure queue");
    }

    if (prio == PriorityLevel::EMERGENCY) {
        std::string rem = emergencyNote.empty() ? "Flagged as Emergency during registration" : emergencyNote;
        addHistoryLocked("EMERGENCY", flight, rem);
    }
    if (st == FlightStatus::DEPARTED) {
        addHistoryLocked("DEPARTED", flight, "Registered as Departed");
    } else if (st == FlightStatus::CANCELLED) {
        addHistoryLocked("CANCELLED", flight, "Registered as Cancelled");
    }

    persistFlightsLocked();
    return {true, 201, successJson("Flight " + cleanNo + " registered with ID #" + std::to_string(assignedId) + ".",
                                   "\"flight\":" + flight.toJson())};
}

ApiResult AirportManager::updateFlight(int id,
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
                                       const std::string& emergencyNote) {
    std::lock_guard<std::mutex> lock(mtx);

    Flight existing;
    if (!bst.search(id, existing)) {
        return {false, 404, errorJson("Flight ID #" + std::to_string(id) + " not found.")};
    }

    std::string newNo = flightNumber.empty() ? existing.getFlightNumber() : JsonUtil::toUpper(JsonUtil::trim(flightNumber));
    std::string newAirline = airline.empty() ? existing.getAirline() : JsonUtil::trim(airline);
    std::string newSource = source.empty() ? existing.getSource() : JsonUtil::toUpper(JsonUtil::trim(source));
    std::string newDest = destination.empty() ? existing.getDestination() : JsonUtil::toUpper(JsonUtil::trim(destination));
    std::string newDep = departureTime.empty() ? existing.getDepartureTime() : JsonUtil::trim(departureTime);
    std::string newArr = arrivalTime.empty() ? existing.getArrivalTime() : JsonUtil::trim(arrivalTime);
    std::string newAir = aircraftType.empty() ? existing.getAircraftType() : JsonUtil::trim(aircraftType);

    std::string err;
    if (!validateFlightInput(newNo, newAirline, newSource, newDest, newDep, newArr, newAir, err)) {
        return {false, 400, errorJson(err)};
    }

    PriorityLevel newPrio = existing.getPriority();
    if (!priorityStr.empty() && !Flight::parsePriority(priorityStr, newPrio)) {
        return {false, 400, errorJson("Invalid Priority Level.")};
    }

    FlightStatus newStatus = existing.getStatus();
    if (!statusStr.empty() && !Flight::parseStatus(statusStr, newStatus)) {
        return {false, 400, errorJson("Invalid Flight Status.")};
    }

    if ((newStatus == FlightStatus::SCHEDULED || newStatus == FlightStatus::WAITING) &&
        hasDuplicateActiveFlightNumberLocked(newNo, id)) {
        return {false, 409, errorJson("Another active flight already uses flight number '" + newNo + "'.")};
    }

    PriorityLevel oldPrio = existing.getPriority();
    FlightStatus oldStatus = existing.getStatus();

    Flight updated = existing;
    updated.setFlightNumber(newNo);
    updated.setAirline(newAirline);
    updated.setSource(newSource);
    updated.setDestination(newDest);
    updated.setDepartureTime(newDep);
    updated.setArrivalTime(newArr);
    updated.setAircraftType(newAir);
    updated.setPriority(newPrio);
    updated.setStatus(newStatus);
    if (!gate.empty()) updated.setGate(JsonUtil::toUpper(JsonUtil::trim(gate)));
    updated.setEmergencyNote(JsonUtil::trim(emergencyNote));

    if (newStatus == FlightStatus::DEPARTED || newStatus == FlightStatus::CANCELLED) {
        if (updated.getProcessedAt().empty()) {
            updated.setProcessedAt(Flight::currentTimestamp());
        }
    }

    bst.updateFlight(updated);
    logOperation("BST", "update", "Updated Flight ID " + std::to_string(id) + " (" + newNo + ")");

    // Synchronize MinHeap and PriorityQueue
    if (updated.isActive()) {
        if (minHeap.contains(id)) minHeap.updateFlight(updated);
        else minHeap.insert(updated);

        if (priorityQueue.contains(id)) priorityQueue.updateFlight(updated);
        else priorityQueue.enqueue(updated);
    } else {
        minHeap.removeById(id);
        priorityQueue.removeById(id);
    }

    // Synchronize Departure FIFO Queue
    if (newStatus == FlightStatus::WAITING) {
        if (departureQueue.contains(id)) departureQueue.updateFlight(updated);
        else departureQueue.enqueue(updated);
    } else {
        departureQueue.removeById(id);
    }

    if (oldPrio != PriorityLevel::EMERGENCY && newPrio == PriorityLevel::EMERGENCY) {
        addHistoryLocked("EMERGENCY", updated, emergencyNote.empty() ? "Escalated to Emergency" : emergencyNote);
        logOperation("MinHeap", "escalate", "Flight " + newNo + " promoted to EMERGENCY (rank 1)");
    }
    if (oldStatus != FlightStatus::DEPARTED && newStatus == FlightStatus::DEPARTED) {
        addHistoryLocked("DEPARTED", updated, "Status updated to Departed");
    } else if (oldStatus != FlightStatus::CANCELLED && newStatus == FlightStatus::CANCELLED) {
        addHistoryLocked("CANCELLED", updated, "Flight cancelled via update");
    }

    persistFlightsLocked();
    return {true, 200, successJson("Flight " + newNo + " updated and all data structures synchronized.",
                                   "\"flight\":" + updated.toJson())};
}

ApiResult AirportManager::cancelFlight(int id, const std::string& reason) {
    std::lock_guard<std::mutex> lock(mtx);

    Flight existing;
    if (!bst.search(id, existing)) {
        return {false, 404, errorJson("Flight ID #" + std::to_string(id) + " not found.")};
    }
    if (existing.getStatus() == FlightStatus::CANCELLED) {
        return {false, 400, errorJson("Flight " + existing.getFlightNumber() + " is already cancelled.")};
    }
    if (existing.getStatus() == FlightStatus::DEPARTED) {
        return {false, 400, errorJson("Cannot cancel a flight that has already departed.")};
    }

    existing.setStatus(FlightStatus::CANCELLED);
    existing.setProcessedAt(Flight::currentTimestamp());

    bst.updateFlight(existing);
    bool removedHeap = minHeap.removeById(id);
    bool removedPQ = priorityQueue.removeById(id);
    bool removedQ = departureQueue.removeById(id);

    std::string note = JsonUtil::trim(reason).empty() ? "Cancelled by airport operations" : JsonUtil::trim(reason);
    addHistoryLocked("CANCELLED", existing, note);

    std::ostringstream det;
    det << "Cancelled " << existing.getFlightNumber() << " (removed from Heap=" << (removedHeap ? "Y" : "N")
        << ", PQ=" << (removedPQ ? "Y" : "N") << ", Queue=" << (removedQ ? "Y" : "N") << ")";
    logOperation("System", "cancelFlight", det.str());

    persistFlightsLocked();
    return {true, 200, successJson("Flight " + existing.getFlightNumber() + " cancelled.",
                                   "\"flight\":" + existing.toJson())};
}

ApiResult AirportManager::markEmergency(int id, const std::string& note) {
    std::lock_guard<std::mutex> lock(mtx);

    Flight existing;
    if (!bst.search(id, existing)) {
        return {false, 404, errorJson("Flight ID #" + std::to_string(id) + " not found.")};
    }
    if (!existing.isActive()) {
        return {false, 400, errorJson("Only scheduled or waiting flights can be escalated to Emergency.")};
    }

    std::string cleanNote = JsonUtil::trim(note).empty() ? "Staff declared emergency priority clearance" : JsonUtil::trim(note);
    existing.setPriority(PriorityLevel::EMERGENCY);
    existing.setEmergencyNote(cleanNote);
    if (existing.getGate().find("EM") != 0) {
        existing.setGate("EM-1");
    }

    bst.updateFlight(existing);
    minHeap.updateFlight(existing);
    priorityQueue.updateFlight(existing);
    if (departureQueue.contains(id)) {
        departureQueue.updateFlight(existing);
    }

    addHistoryLocked("EMERGENCY", existing, cleanNote);
    logOperation("MinHeap", "heapifyUp", "Promoted Flight " + existing.getFlightNumber() + " (ID " + std::to_string(id) + ") to EMERGENCY");
    logOperation("PriorityQueue", "reprioritize", "Moved " + existing.getFlightNumber() + " to Emergency tier");

    persistFlightsLocked();
    return {true, 200, successJson("Flight " + existing.getFlightNumber() + " marked as EMERGENCY priority!",
                                   "\"flight\":" + existing.toJson())};
}

ApiResult AirportManager::deleteFlight(int id, const std::string& sourceStructure) {
    std::lock_guard<std::mutex> lock(mtx);

    Flight removed;
    if (!bst.remove(id, &removed)) {
        return {false, 404, errorJson("Flight ID #" + std::to_string(id) + " not found in BST.")};
    }

    minHeap.removeById(id);
    priorityQueue.removeById(id);
    departureQueue.removeById(id);

    logOperation(sourceStructure, "delete", "Deleted Flight ID " + std::to_string(id) + " (" + removed.getFlightNumber() + ") from BST and synced all structures");
    persistFlightsLocked();

    return {true, 200, successJson("Flight ID #" + std::to_string(id) + " (" + removed.getFlightNumber() + ") deleted from BST and synced.",
                                   "\"deleted\":" + removed.toJson())};
}

ApiResult AirportManager::enqueueDeparture(int id) {
    std::lock_guard<std::mutex> lock(mtx);

    Flight existing;
    if (!bst.search(id, existing)) {
        return {false, 404, errorJson("Flight ID #" + std::to_string(id) + " not found.")};
    }
    if (!existing.isActive()) {
        return {false, 400, errorJson("Only Scheduled flights can be added to the Departure Queue.")};
    }
    if (departureQueue.contains(id)) {
        return {false, 409, errorJson("Flight " + existing.getFlightNumber() + " is already in the Departure Queue.")};
    }

    existing.setStatus(FlightStatus::WAITING);
    bst.updateFlight(existing);
    minHeap.updateFlight(existing);
    priorityQueue.updateFlight(existing);
    departureQueue.enqueue(existing);

    logOperation("FlightQueue", "enqueue", "Enqueued " + existing.getFlightNumber() + " at rear (size=" + std::to_string(departureQueue.size()) + ")");
    persistFlightsLocked();

    return {true, 200, successJson("Flight " + existing.getFlightNumber() + " added to Departure Queue.",
                                   "\"flight\":" + existing.toJson() + ",\"queue\":" + departureQueue.toJson())};
}

ApiResult AirportManager::processNextDeparture() {
    std::lock_guard<std::mutex> lock(mtx);

    Flight front;
    if (!departureQueue.dequeue(front)) {
        return {false, 400, errorJson("Departure Queue is empty. No flights waiting for departure.")};
    }

    front.setStatus(FlightStatus::DEPARTED);
    front.setProcessedAt(Flight::currentTimestamp());

    bst.updateFlight(front);
    minHeap.removeById(front.getId());
    priorityQueue.removeById(front.getId());

    addHistoryLocked("DEPARTED", front, "Processed from FIFO Departure Queue");
    logOperation("FlightQueue", "dequeue", "Dispatched front flight " + front.getFlightNumber() + " (ID " + std::to_string(front.getId()) + ")");
    persistFlightsLocked();

    return {true, 200, successJson("Flight " + front.getFlightNumber() + " departed from FIFO queue!",
                                   "\"departedFlight\":" + front.toJson() + ",\"queue\":" + departureQueue.toJson())};
}

ApiResult AirportManager::getDepartureQueue() const {
    std::lock_guard<std::mutex> lock(mtx);
    return {true, 200, "{\"ok\":true,\"queue\":" + departureQueue.toJson() + "}"};
}

ApiResult AirportManager::getHeapSnapshot() const {
    std::lock_guard<std::mutex> lock(mtx);
    return {true, 200, "{\"ok\":true,\"heap\":" + minHeap.toJson() + "}"};
}

ApiResult AirportManager::extractHighestPriorityFromHeap() {
    std::lock_guard<std::mutex> lock(mtx);

    Flight minFlight;
    if (!minHeap.extractMin(minFlight)) {
        return {false, 400, errorJson("Min-Heap is empty. No active flights to extract.")};
    }

    minFlight.setStatus(FlightStatus::DEPARTED);
    minFlight.setProcessedAt(Flight::currentTimestamp());

    bst.updateFlight(minFlight);
    priorityQueue.removeById(minFlight.getId());
    departureQueue.removeById(minFlight.getId());

    std::string remark = (minFlight.getPriority() == PriorityLevel::EMERGENCY)
        ? "Emergency flight extracted first from Min-Heap"
        : "Highest-priority flight extracted from Min-Heap";
    addHistoryLocked("DEPARTED", minFlight, remark);
    logOperation("MinHeap", "extractMin", "Extracted " + minFlight.getFlightNumber() + " [Priority=" + Flight::priorityToString(minFlight.getPriority()) + ", Seq=" + std::to_string(minFlight.getSequenceNumber()) + "]");

    persistFlightsLocked();
    return {true, 200, successJson("Extracted highest-priority flight " + minFlight.getFlightNumber() + " from Min-Heap!",
                                   "\"extractedFlight\":" + minFlight.toJson() + ",\"heap\":" + minHeap.toJson())};
}

ApiResult AirportManager::runHeapify() {
    std::lock_guard<std::mutex> lock(mtx);
    minHeap.buildHeap();
    bool valid = minHeap.isValidMinHeap();
    logOperation("MinHeap", "buildHeap", "Executed Floyd's bottom-up heapify on " + std::to_string(minHeap.size()) + " elements (valid=" + (valid ? "true" : "false") + ")");
    return {true, 200, successJson("Manual Heapify (buildHeap) completed successfully.",
                                   "\"heap\":" + minHeap.toJson())};
}

ApiResult AirportManager::removeFromHeap(int id) {
    std::lock_guard<std::mutex> lock(mtx);

    Flight removed;
    if (!minHeap.removeById(id, &removed)) {
        return {false, 404, errorJson("Flight ID #" + std::to_string(id) + " not found in active Min-Heap.")};
    }

    removed.setStatus(FlightStatus::CANCELLED);
    removed.setProcessedAt(Flight::currentTimestamp());

    bst.updateFlight(removed);
    priorityQueue.removeById(id);
    departureQueue.removeById(id);

    addHistoryLocked("CANCELLED", removed, "Removed via Min-Heap deletion");
    logOperation("MinHeap", "removeById", "Removed Flight ID " + std::to_string(id) + " (" + removed.getFlightNumber() + ") and re-heapified");
    persistFlightsLocked();

    return {true, 200, successJson("Removed Flight " + removed.getFlightNumber() + " from Min-Heap and synced structures.",
                                   "\"removedFlight\":" + removed.toJson() + ",\"heap\":" + minHeap.toJson())};
}

ApiResult AirportManager::getPriorityQueueSnapshot() const {
    std::lock_guard<std::mutex> lock(mtx);
    return {true, 200, "{\"ok\":true,\"priorityQueue\":" + priorityQueue.toJson() + "}"};
}

ApiResult AirportManager::processNextFromPriorityQueue() {
    std::lock_guard<std::mutex> lock(mtx);

    Flight nextFlight;
    if (!priorityQueue.dequeue(nextFlight)) {
        return {false, 400, errorJson("Priority Queue is empty. No pending flights to process.")};
    }

    nextFlight.setStatus(FlightStatus::DEPARTED);
    nextFlight.setProcessedAt(Flight::currentTimestamp());

    bst.updateFlight(nextFlight);
    minHeap.removeById(nextFlight.getId());
    departureQueue.removeById(nextFlight.getId());

    addHistoryLocked("DEPARTED", nextFlight, "Processed via Priority Queue (" + Flight::priorityToString(nextFlight.getPriority()) + ", seq=" + std::to_string(nextFlight.getSequenceNumber()) + ")");
    logOperation("PriorityQueue", "dequeue", "Processed highest-priority flight " + nextFlight.getFlightNumber() + " [Priority=" + Flight::priorityToString(nextFlight.getPriority()) + "]");

    persistFlightsLocked();
    return {true, 200, successJson("Processed highest-priority flight " + nextFlight.getFlightNumber() + "!",
                                   "\"processedFlight\":" + nextFlight.toJson() + ",\"priorityQueue\":" + priorityQueue.toJson())};
}

ApiResult AirportManager::getBSTSnapshot() const {
    std::lock_guard<std::mutex> lock(mtx);
    return {true, 200, "{\"ok\":true,\"bst\":" + bst.toJson() + "}"};
}

ApiResult AirportManager::searchBST(int id) {
    std::lock_guard<std::mutex> lock(mtx);
    BSTSearchResult res = bst.searchWithPath(id);

    std::ostringstream pathJson;
    pathJson << "[";
    for (size_t i = 0; i < res.pathIds.size(); ++i) {
        if (i > 0) pathJson << ",";
        pathJson << res.pathIds[i];
    }
    pathJson << "]";

    logOperation("BST", "search",
                 "Search ID " + std::to_string(id) + ": " +
                 (res.found ? "FOUND" : "NOT FOUND") + " in " +
                 std::to_string(res.comparisons) + " comparison(s)");

    std::ostringstream oss;
    oss << "{\"ok\":true,"
        << "\"found\":" << (res.found ? "true" : "false") << ","
        << "\"targetId\":" << id << ","
        << "\"comparisons\":" << res.comparisons << ","
        << "\"path\":" << pathJson.str() << ","
        << "\"flight\":" << (res.found ? res.flight.toJson() : "null")
        << "}";
    return {true, 200, oss.str()};
}

ApiResult AirportManager::getDashboard() const {
    std::lock_guard<std::mutex> lock(mtx);

    auto allFlights = bst.inorder();
    int totalScheduled = 0;
    int waitingCount = 0;
    int departedCount = 0;
    int cancelledCount = 0;
    int emergencyActive = 0;

    std::vector<Flight> upcoming;
    std::vector<Flight> emergencyAlerts;

    for (const auto& f : allFlights) {
        if (f.getStatus() == FlightStatus::SCHEDULED) {
            ++totalScheduled;
            upcoming.push_back(f);
        } else if (f.getStatus() == FlightStatus::WAITING) {
            ++totalScheduled;
            ++waitingCount;
            upcoming.push_back(f);
        } else if (f.getStatus() == FlightStatus::DEPARTED) {
            ++departedCount;
        } else if (f.getStatus() == FlightStatus::CANCELLED) {
            ++cancelledCount;
        }

        if (f.isActive() && f.getPriority() == PriorityLevel::EMERGENCY) {
            ++emergencyActive;
            emergencyAlerts.push_back(f);
        }
    }

    // Count historical departed & cancelled flights too (including older archived records not in active BST)
    std::vector<HistoryRecord> recentDeparted;
    int historyDeparted = 0;
    int historyCancelled = 0;
    for (auto it = history.rbegin(); it != history.rend(); ++it) {
        if (it->recordType == "DEPARTED") {
            ++historyDeparted;
            if (recentDeparted.size() < 6) recentDeparted.push_back(*it);
        } else if (it->recordType == "CANCELLED") {
            ++historyCancelled;
        }
    }

    int effectiveDeparted = std::max(departedCount, historyDeparted);
    int effectiveCancelled = std::max(cancelledCount, historyCancelled);
    int availableSlots = std::max(0, totalDepartureSlots - waitingCount);

    // Sort upcoming by priority rank then departure time
    std::sort(upcoming.begin(), upcoming.end(),
              [](const Flight& a, const Flight& b) {
                  if (a.getDepartureTime() != b.getDepartureTime()) {
                      return a.getDepartureTime() < b.getDepartureTime();
                  }
                  return a.hasHigherPriorityThan(b);
              });

    std::ostringstream oss;
    oss << "{\"ok\":true,\"stats\":{"
        << "\"totalScheduled\":" << totalScheduled << ","
        << "\"waitingForDeparture\":" << waitingCount << ","
        << "\"departed\":" << effectiveDeparted << ","
        << "\"cancelled\":" << effectiveCancelled << ","
        << "\"emergencyFlights\":" << emergencyActive << ","
        << "\"totalDepartureSlots\":" << totalDepartureSlots << ","
        << "\"availableSlots\":" << availableSlots << ","
        << "\"totalManaged\":" << (totalScheduled + effectiveDeparted + effectiveCancelled) << ","
        << "\"nextFlightId\":" << nextFlightId
        << "},\"dsStatus\":{"
        << "\"minHeapSize\":" << minHeap.size() << ","
        << "\"minHeapValid\":" << (minHeap.isValidMinHeap() ? "true" : "false") << ","
        << "\"bstSize\":" << bst.size() << ","
        << "\"bstHeight\":" << bst.getHeight() << ","
        << "\"priorityQueueSize\":" << priorityQueue.size() << ","
        << "\"departureQueueSize\":" << departureQueue.size()
        << "},\"upcoming\":[";
    for (size_t i = 0; i < upcoming.size() && i < 8; ++i) {
        if (i > 0) oss << ",";
        oss << upcoming[i].toJson();
    }
    oss << "],\"emergencyAlerts\":[";
    for (size_t i = 0; i < emergencyAlerts.size(); ++i) {
        if (i > 0) oss << ",";
        oss << emergencyAlerts[i].toJson();
    }
    oss << "],\"recentlyDeparted\":[";
    for (size_t i = 0; i < recentDeparted.size(); ++i) {
        if (i > 0) oss << ",";
        oss << recentDeparted[i].toJson();
    }
    oss << "],\"recentLogs\":[";
    for (size_t i = 0; i < operationLogs.size() && i < 8; ++i) {
        if (i > 0) oss << ",";
        oss << "{"
            << "\"timestamp\":" << JsonUtil::quote(operationLogs[i].timestamp) << ","
            << "\"structure\":" << JsonUtil::quote(operationLogs[i].structure) << ","
            << "\"operation\":" << JsonUtil::quote(operationLogs[i].operation) << ","
            << "\"details\":" << JsonUtil::quote(operationLogs[i].details)
            << "}";
    }
    oss << "]}";
    return {true, 200, oss.str()};
}

ApiResult AirportManager::getFlights(const std::string& query,
                                     const std::string& priorityFilter,
                                     const std::string& statusFilter,
                                     const std::string& airlineFilter,
                                     const std::string& destinationFilter,
                                     const std::string& timeFrom,
                                     const std::string& timeTo,
                                     const std::string& sortBy,
                                     const std::string& sortDir) const {
    std::lock_guard<std::mutex> lock(mtx);

    auto all = bst.inorder();
    std::string q = JsonUtil::toLower(JsonUtil::trim(query));
    std::string pFilter = JsonUtil::toUpper(JsonUtil::trim(priorityFilter));
    std::string sFilter = JsonUtil::toUpper(JsonUtil::trim(statusFilter));
    std::string aFilter = JsonUtil::toLower(JsonUtil::trim(airlineFilter));
    std::string dFilter = JsonUtil::toLower(JsonUtil::trim(destinationFilter));
    std::string tFrom = JsonUtil::trim(timeFrom);
    std::string tTo = JsonUtil::trim(timeTo);

    std::vector<Flight> filtered;
    for (const auto& f : all) {
        if (!pFilter.empty() && pFilter != "ALL" && Flight::priorityToString(f.getPriority()) != pFilter) {
            continue;
        }
        if (!sFilter.empty() && sFilter != "ALL" && Flight::statusToString(f.getStatus()) != sFilter) {
            continue;
        }
        if (!aFilter.empty() && JsonUtil::toLower(f.getAirline()).find(aFilter) == std::string::npos) {
            continue;
        }
        if (!dFilter.empty() && JsonUtil::toLower(f.getDestination()).find(dFilter) == std::string::npos) {
            continue;
        }
        if (!tFrom.empty() && Flight::isValidTimeFormat(tFrom) && f.getDepartureTime() < tFrom) {
            continue;
        }
        if (!tTo.empty() && Flight::isValidTimeFormat(tTo) && f.getDepartureTime() > tTo) {
            continue;
        }
        if (!q.empty()) {
            std::string hay = JsonUtil::toLower(
                std::to_string(f.getId()) + " " +
                f.getFlightNumber() + " " +
                f.getAirline() + " " +
                f.getSource() + " " +
                f.getDestination() + " " +
                f.getAircraftType() + " " +
                Flight::statusToString(f.getStatus()) + " " +
                Flight::priorityToString(f.getPriority()) + " " +
                f.getGate()
            );
            if (hay.find(q) == std::string::npos) continue;
        }
        filtered.push_back(f);
    }

    bool desc = (JsonUtil::toLower(sortDir) == "desc");
    std::string sb = JsonUtil::toLower(sortBy);
    std::sort(filtered.begin(), filtered.end(), [&](const Flight& a, const Flight& b) {
        int cmp = 0;
        if (sb == "flightnumber") cmp = a.getFlightNumber().compare(b.getFlightNumber());
        else if (sb == "airline") cmp = a.getAirline().compare(b.getAirline());
        else if (sb == "destination") cmp = a.getDestination().compare(b.getDestination());
        else if (sb == "departuretime") cmp = a.getDepartureTime().compare(b.getDepartureTime());
        else if (sb == "priority") {
            cmp = (a.getPriorityRank() < b.getPriorityRank()) ? -1 : (a.getPriorityRank() > b.getPriorityRank() ? 1 : 0);
        } else if (sb == "status") {
            cmp = Flight::statusToString(a.getStatus()).compare(Flight::statusToString(b.getStatus()));
        } else if (sb == "sequence") {
            cmp = (a.getSequenceNumber() < b.getSequenceNumber()) ? -1 : (a.getSequenceNumber() > b.getSequenceNumber() ? 1 : 0);
        } else {
            cmp = (a.getId() < b.getId()) ? -1 : (a.getId() > b.getId() ? 1 : 0);
        }
        return desc ? (cmp > 0) : (cmp < 0);
    });

    std::ostringstream oss;
    oss << "{\"ok\":true,\"count\":" << filtered.size()
        << ",\"nextFlightId\":" << nextFlightId
        << ",\"flights\":[";
    for (size_t i = 0; i < filtered.size(); ++i) {
        if (i > 0) oss << ",";
        oss << filtered[i].toJson();
    }
    oss << "]}";
    return {true, 200, oss.str()};
}

ApiResult AirportManager::getFlightById(int id) {
    return searchBST(id);
}

ApiResult AirportManager::getHistory(const std::string& typeFilter) const {
    std::lock_guard<std::mutex> lock(mtx);
    std::string tf = JsonUtil::toUpper(JsonUtil::trim(typeFilter));

    std::ostringstream oss;
    oss << "{\"ok\":true,\"records\":[";
    bool first = true;
    int totalMatched = 0;
    for (auto it = history.rbegin(); it != history.rend(); ++it) {
        if (!tf.empty() && tf != "ALL" && it->recordType != tf) continue;
        if (!first) oss << ",";
        first = false;
        oss << it->toJson();
        ++totalMatched;
    }
    oss << "],\"count\":" << totalMatched << "}";
    return {true, 200, oss.str()};
}

ApiResult AirportManager::getReports() const {
    std::lock_guard<std::mutex> lock(mtx);

    auto allFlights = bst.inorder();
    std::map<std::string, int> byAirline;
    std::map<std::string, int> byDestination;
    std::map<std::string, int> byPriority;
    std::map<std::string, int> byStatus;

    int totalEmergencyActive = 0;
    for (const auto& f : allFlights) {
        byAirline[f.getAirline()]++;
        byDestination[f.getDestination()]++;
        byPriority[Flight::priorityToString(f.getPriority())]++;
        byStatus[Flight::statusToString(f.getStatus())]++;
        if (f.isActive() && f.getPriority() == PriorityLevel::EMERGENCY) ++totalEmergencyActive;
    }

    int totalDepartedHistory = 0;
    int totalCancelledHistory = 0;
    int totalEmergencyHistory = 0;
    for (const auto& rec : history) {
        if (rec.recordType == "DEPARTED") {
            ++totalDepartedHistory;
            // Include archived flights not in current BST inside airline/destination distribution if absent
            if (!bst.contains(rec.flight.getId())) {
                byAirline[rec.flight.getAirline()]++;
                byDestination[rec.flight.getDestination()]++;
            }
        } else if (rec.recordType == "CANCELLED") {
            ++totalCancelledHistory;
            if (!bst.contains(rec.flight.getId())) {
                byAirline[rec.flight.getAirline()]++;
                byDestination[rec.flight.getDestination()]++;
            }
        } else if (rec.recordType == "EMERGENCY") {
            ++totalEmergencyHistory;
        }
    }

    auto serializeCountMap = [](const std::map<std::string, int>& m) {
        std::vector<std::pair<std::string, int>> items(m.begin(), m.end());
        std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) {
            if (a.second != b.second) return a.second > b.second;
            return a.first < b.first;
        });
        std::ostringstream s;
        s << "[";
        for (size_t i = 0; i < items.size(); ++i) {
            if (i > 0) s << ",";
            s << "{\"label\":" << JsonUtil::quote(items[i].first)
              << ",\"count\":" << items[i].second << "}";
        }
        s << "]";
        return s.str();
    };

    int activeCount = minHeap.size();
    int totalManaged = activeCount + totalDepartedHistory + totalCancelledHistory;

    std::ostringstream oss;
    oss << "{\"ok\":true,\"summary\":{"
        << "\"totalManaged\":" << totalManaged << ","
        << "\"activeFlights\":" << activeCount << ","
        << "\"totalDeparted\":" << totalDepartedHistory << ","
        << "\"totalCancelled\":" << totalCancelledHistory << ","
        << "\"totalEmergency\":" << std::max(totalEmergencyActive, totalEmergencyHistory) << ","
        << "\"emergencyActive\":" << totalEmergencyActive << ","
        << "\"emergencyHistory\":" << totalEmergencyHistory
        << "},"
        << "\"byAirline\":" << serializeCountMap(byAirline) << ","
        << "\"byDestination\":" << serializeCountMap(byDestination) << ","
        << "\"byPriority\":" << serializeCountMap(byPriority) << ","
        << "\"byStatus\":" << serializeCountMap(byStatus)
        << "}";
    return {true, 200, oss.str()};
}

ApiResult AirportManager::getLogs() const {
    std::lock_guard<std::mutex> lock(mtx);
    std::ostringstream oss;
    oss << "{\"ok\":true,\"logs\":[";
    for (size_t i = 0; i < operationLogs.size(); ++i) {
        if (i > 0) oss << ",";
        oss << "{"
            << "\"timestamp\":" << JsonUtil::quote(operationLogs[i].timestamp) << ","
            << "\"structure\":" << JsonUtil::quote(operationLogs[i].structure) << ","
            << "\"operation\":" << JsonUtil::quote(operationLogs[i].operation) << ","
            << "\"details\":" << JsonUtil::quote(operationLogs[i].details)
            << "}";
    }
    oss << "]}";
    return {true, 200, oss.str()};
}
