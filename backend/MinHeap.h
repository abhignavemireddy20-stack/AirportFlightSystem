#ifndef MIN_HEAP_H
#define MIN_HEAP_H

#include "Flight.h"
#include <vector>
#include <string>
#include <sstream>
#include <algorithm>
#include <cmath>

/**
 * MinHeap
 * Manual array-based Binary Min-Heap implementation (no std::priority_queue).
 *
 * Heap Ordering Key (smaller key = higher urgency, sits closer to root):
 *   1. priorityRank: EMERGENCY (1) < HIGH (2) < NORMAL (3)
 *   2. sequenceNumber: lower sequenceNumber first (FIFO order for equal priority)
 */
class MinHeap {
private:
    std::vector<Flight> heap;

    int parent(int index) const { return (index - 1) / 2; }
    int leftChild(int index) const { return 2 * index + 1; }
    int rightChild(int index) const { return 2 * index + 2; }

    bool isHigherPriority(const Flight& a, const Flight& b) const {
        return a.hasHigherPriorityThan(b);
    }

    void swapNodes(int i, int j) {
        Flight temp = heap[i];
        heap[i] = heap[j];
        heap[j] = temp;
    }

public:
    MinHeap() = default;

    int size() const { return static_cast<int>(heap.size()); }
    bool isEmpty() const { return heap.empty(); }
    void clear() { heap.clear(); }

    // Bubble element at index upward until Min-Heap property holds. O(log n)
    void heapifyUp(int index) {
        while (index > 0) {
            int p = parent(index);
            if (isHigherPriority(heap[index], heap[p])) {
                swapNodes(index, p);
                index = p;
            } else {
                break;
            }
        }
    }

    // Push element at index downward until Min-Heap property holds. O(log n)
    void heapifyDown(int index) {
        int n = static_cast<int>(heap.size());
        while (true) {
            int left = leftChild(index);
            int right = rightChild(index);
            int smallest = index;

            if (left < n && isHigherPriority(heap[left], heap[smallest])) {
                smallest = left;
            }
            if (right < n && isHigherPriority(heap[right], heap[smallest])) {
                smallest = right;
            }
            if (smallest != index) {
                swapNodes(index, smallest);
                index = smallest;
            } else {
                break;
            }
        }
    }

    // Floyd's bottom-up buildHeap / Heapify entire array. O(n)
    void buildHeap() {
        int n = static_cast<int>(heap.size());
        for (int i = (n / 2) - 1; i >= 0; --i) {
            heapifyDown(i);
        }
    }

    // Insert a flight into the Min-Heap. O(log n)
    void insert(const Flight& flight) {
        heap.push_back(flight);
        heapifyUp(static_cast<int>(heap.size()) - 1);
    }

    // Peek at highest-priority flight (root index 0). O(1)
    bool peek(Flight& outFlight) const {
        if (heap.empty()) return false;
        outFlight = heap[0];
        return true;
    }

    // Extract and remove highest-priority flight (root). O(log n)
    bool extractMin(Flight& outFlight) {
        if (heap.empty()) return false;
        outFlight = heap[0];
        heap[0] = heap.back();
        heap.pop_back();
        if (!heap.empty()) {
            heapifyDown(0);
        }
        return true;
    }

    // Remove a specific flight by Flight ID and restore heap property. O(n)
    bool removeById(int flightId, Flight* removedOut = nullptr) {
        int idx = -1;
        for (int i = 0; i < static_cast<int>(heap.size()); ++i) {
            if (heap[i].getId() == flightId) {
                idx = i;
                break;
            }
        }
        if (idx == -1) return false;
        if (removedOut) *removedOut = heap[idx];

        int lastIdx = static_cast<int>(heap.size()) - 1;
        if (idx == lastIdx) {
            heap.pop_back();
            return true;
        }
        heap[idx] = heap[lastIdx];
        heap.pop_back();
        // Either sift up or sift down depending on replaced value
        if (idx > 0 && isHigherPriority(heap[idx], heap[parent(idx)])) {
            heapifyUp(idx);
        } else {
            heapifyDown(idx);
        }
        return true;
    }

    // Update a flight's details and re-heapify if priority changed. O(n)
    bool updateFlight(const Flight& updated) {
        for (int i = 0; i < static_cast<int>(heap.size()); ++i) {
            if (heap[i].getId() == updated.getId()) {
                heap[i] = updated;
                if (i > 0 && isHigherPriority(heap[i], heap[parent(i)])) {
                    heapifyUp(i);
                } else {
                    heapifyDown(i);
                }
                return true;
            }
        }
        return false;
    }

    bool contains(int flightId) const {
        for (const auto& f : heap) {
            if (f.getId() == flightId) return true;
        }
        return false;
    }

    // Verify Min-Heap invariant for all parent-child relationships
    bool isValidMinHeap() const {
        int n = static_cast<int>(heap.size());
        for (int i = 0; i < n; ++i) {
            int l = leftChild(i);
            int r = rightChild(i);
            if (l < n && isHigherPriority(heap[l], heap[i])) return false;
            if (r < n && isHigherPriority(heap[r], heap[i])) return false;
        }
        return true;
    }

    int getHeight() const {
        if (heap.empty()) return 0;
        return static_cast<int>(std::floor(std::log2(static_cast<double>(heap.size())))) + 1;
    }

    const std::vector<Flight>& getElements() const {
        return heap;
    }

    std::string toJson() const {
        std::ostringstream oss;
        oss << "{";
        oss << "\"size\":" << size() << ",";
        oss << "\"height\":" << getHeight() << ",";
        oss << "\"isValid\":" << (isValidMinHeap() ? "true" : "false") << ",";
        oss << "\"minFlight\":" << (heap.empty() ? "null" : heap[0].toJson()) << ",";
        oss << "\"elements\":[";
        for (size_t i = 0; i < heap.size(); ++i) {
            if (i > 0) oss << ",";
            int p = (i == 0) ? -1 : parent(static_cast<int>(i));
            int l = leftChild(static_cast<int>(i));
            int r = rightChild(static_cast<int>(i));
            oss << "{"
                << "\"index\":" << i << ","
                << "\"parentIndex\":" << p << ","
                << "\"leftIndex\":" << (l < static_cast<int>(heap.size()) ? l : -1) << ","
                << "\"rightIndex\":" << (r < static_cast<int>(heap.size()) ? r : -1) << ","
                << "\"flight\":" << heap[i].toJson()
                << "}";
        }
        oss << "]}";
        return oss.str();
    }
};

#endif // MIN_HEAP_H
