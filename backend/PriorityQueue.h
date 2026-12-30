#ifndef PRIORITY_QUEUE_H
#define PRIORITY_QUEUE_H

#include "Flight.h"
#include <vector>
#include <string>
#include <sstream>

/**
 * PriorityQueue
 * Manual pointer-based Priority Queue (sorted singly linked list).
 * Distinct from the array-based MinHeap to demonstrate two independent
 * advanced priority structures in C++.
 *
 * Ordering Rules:
 *   1. EMERGENCY flights first (rank 1)
 *   2. HIGH priority flights second (rank 2)
 *   3. NORMAL priority flights third (rank 3)
 *   4. FIFO scheduling order (lower sequenceNumber first) for equal priority
 *
 * Time Complexity:
 *   - enqueue(): O(n) sorted insertion
 *   - dequeue(): O(1) head removal
 *   - peek():    O(1)
 */
class PriorityQueue {
private:
    struct PQNode {
        Flight data;
        PQNode* next;

        explicit PQNode(const Flight& f) : data(f), next(nullptr) {}
    };

    PQNode* head;
    int count;

public:
    PriorityQueue() : head(nullptr), count(0) {}

    ~PriorityQueue() { clear(); }

    PriorityQueue(const PriorityQueue&) = delete;
    PriorityQueue& operator=(const PriorityQueue&) = delete;

    void clear() {
        while (head) {
            PQNode* temp = head;
            head = head->next;
            delete temp;
        }
        count = 0;
    }

    int size() const { return count; }
    bool isEmpty() const { return head == nullptr; }

    // Insert flight keeping list sorted by Priority then FIFO sequenceNumber. O(n)
    void enqueue(const Flight& flight) {
        PQNode* newNode = new PQNode(flight);
        if (!head || flight.hasHigherPriorityThan(head->data)) {
            newNode->next = head;
            head = newNode;
            ++count;
            return;
        }
        PQNode* current = head;
        while (current->next && !flight.hasHigherPriorityThan(current->next->data)) {
            current = current->next;
        }
        newNode->next = current->next;
        current->next = newNode;
        ++count;
    }

    // Remove and return the highest-priority flight. O(1)
    bool dequeue(Flight& outFlight) {
        if (!head) return false;
        PQNode* temp = head;
        outFlight = temp->data;
        head = head->next;
        delete temp;
        --count;
        return true;
    }

    bool peek(Flight& outFlight) const {
        if (!head) return false;
        outFlight = head->data;
        return true;
    }

    bool removeById(int flightId, Flight* removedOut = nullptr) {
        if (!head) return false;
        if (head->data.getId() == flightId) {
            PQNode* temp = head;
            if (removedOut) *removedOut = temp->data;
            head = head->next;
            delete temp;
            --count;
            return true;
        }
        PQNode* current = head;
        while (current->next) {
            if (current->next->data.getId() == flightId) {
                PQNode* temp = current->next;
                if (removedOut) *removedOut = temp->data;
                current->next = temp->next;
                delete temp;
                --count;
                return true;
            }
            current = current->next;
        }
        return false;
    }

    bool updateFlight(const Flight& updated) {
        if (removeById(updated.getId())) {
            enqueue(updated);
            return true;
        }
        return false;
    }

    bool contains(int flightId) const {
        PQNode* current = head;
        while (current) {
            if (current->data.getId() == flightId) return true;
            current = current->next;
        }
        return false;
    }

    std::vector<Flight> getPendingFlights() const {
        std::vector<Flight> result;
        result.reserve(count);
        PQNode* current = head;
        while (current) {
            result.push_back(current->data);
            current = current->next;
        }
        return result;
    }

    std::string toJson() const {
        auto list = getPendingFlights();
        int emergencyCount = 0;
        int highCount = 0;
        int normalCount = 0;
        for (const auto& f : list) {
            if (f.getPriority() == PriorityLevel::EMERGENCY) ++emergencyCount;
            else if (f.getPriority() == PriorityLevel::HIGH) ++highCount;
            else ++normalCount;
        }

        std::ostringstream oss;
        oss << "{";
        oss << "\"size\":" << count << ",";
        oss << "\"emergencyCount\":" << emergencyCount << ",";
        oss << "\"highCount\":" << highCount << ",";
        oss << "\"normalCount\":" << normalCount << ",";
        oss << "\"nextFlight\":" << (head ? head->data.toJson() : "null") << ",";
        oss << "\"items\":[";
        for (size_t i = 0; i < list.size(); ++i) {
            if (i > 0) oss << ",";
            oss << "{"
                << "\"position\":" << (i + 1) << ","
                << "\"flight\":" << list[i].toJson()
                << "}";
        }
        oss << "]}";
        return oss.str();
    }
};

#endif // PRIORITY_QUEUE_H
