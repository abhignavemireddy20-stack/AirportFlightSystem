#ifndef FLIGHT_QUEUE_H
#define FLIGHT_QUEUE_H

#include "Flight.h"
#include <vector>
#include <string>
#include <sstream>

/**
 * FlightQueue
 * Manual pointer-based FIFO (First-In, First-Out) Queue using a linked list.
 * Manages flights currently lined up for runway departure.
 *
 * Time Complexity:
 *   - enqueue(): O(1) insert at rear
 *   - dequeue(): O(1) remove from front
 *   - peekFront(): O(1)
 */
class FlightQueue {
private:
    struct QNode {
        Flight data;
        QNode* next;

        explicit QNode(const Flight& f) : data(f), next(nullptr) {}
    };

    QNode* frontPtr;
    QNode* rearPtr;
    int count;

public:
    FlightQueue() : frontPtr(nullptr), rearPtr(nullptr), count(0) {}

    ~FlightQueue() { clear(); }

    FlightQueue(const FlightQueue&) = delete;
    FlightQueue& operator=(const FlightQueue&) = delete;

    void clear() {
        while (frontPtr) {
            QNode* temp = frontPtr;
            frontPtr = frontPtr->next;
            delete temp;
        }
        rearPtr = nullptr;
        count = 0;
    }

    int size() const { return count; }
    bool isEmpty() const { return frontPtr == nullptr; }

    // Add flight to rear of FIFO queue. O(1)
    void enqueue(const Flight& flight) {
        if (contains(flight.getId())) {
            updateFlight(flight);
            return;
        }
        QNode* newNode = new QNode(flight);
        if (!rearPtr) {
            frontPtr = rearPtr = newNode;
        } else {
            rearPtr->next = newNode;
            rearPtr = newNode;
        }
        ++count;
    }

    // Remove and return flight at front of FIFO queue. O(1)
    bool dequeue(Flight& outFlight) {
        if (!frontPtr) return false;
        QNode* temp = frontPtr;
        outFlight = temp->data;
        frontPtr = frontPtr->next;
        if (!frontPtr) {
            rearPtr = nullptr;
        }
        delete temp;
        --count;
        return true;
    }

    bool peekFront(Flight& outFlight) const {
        if (!frontPtr) return false;
        outFlight = frontPtr->data;
        return true;
    }

    bool peekRear(Flight& outFlight) const {
        if (!rearPtr) return false;
        outFlight = rearPtr->data;
        return true;
    }

    bool contains(int flightId) const {
        QNode* current = frontPtr;
        while (current) {
            if (current->data.getId() == flightId) return true;
            current = current->next;
        }
        return false;
    }

    bool updateFlight(const Flight& updated) {
        QNode* current = frontPtr;
        while (current) {
            if (current->data.getId() == updated.getId()) {
                current->data = updated;
                return true;
            }
            current = current->next;
        }
        return false;
    }

    bool removeById(int flightId, Flight* removedOut = nullptr) {
        if (!frontPtr) return false;
        if (frontPtr->data.getId() == flightId) {
            QNode* temp = frontPtr;
            if (removedOut) *removedOut = temp->data;
            frontPtr = frontPtr->next;
            if (!frontPtr) rearPtr = nullptr;
            delete temp;
            --count;
            return true;
        }
        QNode* prev = frontPtr;
        QNode* current = frontPtr->next;
        while (current) {
            if (current->data.getId() == flightId) {
                if (removedOut) *removedOut = current->data;
                prev->next = current->next;
                if (current == rearPtr) {
                    rearPtr = prev;
                }
                delete current;
                --count;
                return true;
            }
            prev = current;
            current = current->next;
        }
        return false;
    }

    std::vector<Flight> getAll() const {
        std::vector<Flight> result;
        result.reserve(count);
        QNode* current = frontPtr;
        while (current) {
            result.push_back(current->data);
            current = current->next;
        }
        return result;
    }

    std::string toJson() const {
        auto list = getAll();
        std::ostringstream oss;
        oss << "{";
        oss << "\"size\":" << count << ",";
        oss << "\"frontFlight\":" << (frontPtr ? frontPtr->data.toJson() : "null") << ",";
        oss << "\"rearFlight\":" << (rearPtr ? rearPtr->data.toJson() : "null") << ",";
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

#endif // FLIGHT_QUEUE_H
