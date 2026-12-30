# AeroCommand — Airport Flight Scheduling & Management System

A full-stack **Airport Flight Scheduling and Management System** built with a **C++17 REST API backend** (zero external dependencies) and a **modern navy-and-white web operations dashboard**. Designed specifically for a college-level **Term-2 Advanced Data Structures** project and viva examination.

---

## 1. Advanced Data Structures Implemented (100% Manual in C++17)

Every core data structure is implemented from scratch in its own C++ class — **no** `std::priority_queue`, `std::queue`, or JavaScript re-implementations.

| Data Structure | File | Implementation | Purpose | Complexity |
| :--- | :--- | :--- | :--- | :--- |
| **Binary Min-Heap** | `backend/MinHeap.h` | Dynamic array with manual `parent`, `left`, `right`, `heapifyUp`, `heapifyDown`, `buildHeap` | Efficient priority extraction keyed by `(priorityRank, sequenceNumber)` | Insert `O(log n)`, Extract Min `O(log n)`, Peek `O(1)`, Heapify `O(n)` |
| **Binary Search Tree** | `backend/BinarySearchTree.h` | Pointer-based `BSTNode` keyed by numeric Flight ID | Fast flight lookup with traversal path trace, deletion (all 3 cases), Inorder / Preorder / Postorder traversals | Avg Search/Insert/Delete `O(log n)` |
| **Priority Queue** | `backend/PriorityQueue.h` | Pointer-based sorted singly linked list (`PQNode* head`) | Distinct from Min-Heap; enforces `EMERGENCY → HIGH → NORMAL` with FIFO tie-breaking via `sequenceNumber` | Enqueue `O(n)`, Dequeue `O(1)`, Peek `O(1)` |
| **FIFO Departure Queue** | `backend/FlightQueue.h` | Pointer-based linked queue (`frontPtr`, `rearPtr`) | Runway departure line strictly preserving First-In, First-Out order | Enqueue `O(1)`, Dequeue `O(1)`, Peek `O(1)` |

All four data structures are coordinated and kept **strictly synchronized** by `AirportManager` (`backend/AirportManager.h` / `AirportManager.cpp`), guarded with `std::mutex` for thread-safe HTTP handling.

---

## 2. Project Structure

```text
AirportFlightSystem/
├── backend/
│   ├── main.cpp              # REST API router & server entrypoint
│   ├── HttpServer.h          # Lightweight cross-platform C++17 HTTP/1.1 server (Winsock2 / POSIX)
│   ├── JsonUtil.h            # Self-contained JSON escaping, parsing & URL utilities
│   ├── Flight.h              # Flight & HistoryRecord classes, enums & interfaces
│   ├── Flight.cpp            # Serialization (JSON / CSV), validation & timestamp helpers
│   ├── MinHeap.h             # Manual Binary Min-Heap
│   ├── BinarySearchTree.h    # Manual Binary Search Tree with path tracing & traversals
│   ├── PriorityQueue.h       # Manual Linked-List Priority Queue (FIFO tie-break)
│   ├── FlightQueue.h         # Manual Linked-List FIFO Departure Queue
│   ├── AirportManager.h      # Central orchestrator declaration
│   ├── AirportManager.cpp    # Synchronized business logic, validation, reports & logs
│   ├── file_handler.h        # Atomic CSV persistence for flights & history
│   └── airport_server.exe    # Pre-compiled standalone Windows executable
├── frontend/
│   ├── index.html            # 10-section airport operations dashboard UI
│   ├── style.css             # Dark navy, white & light-blue responsive theme
│   └── script.js             # Pure REST API client + SVG Heap/BST visualizers
├── data/
│   ├── flights.txt           # Active & scheduled flights (CSV, saved in BST preorder)
│   └── flight_history.txt    # Permanent log of departed, cancelled & emergency flights
└── README.md
```

---

## 3. How to Build & Run

### Option A: Run the Pre-Compiled Windows Server
From inside `AirportFlightSystem/`:
```powershell
.\backend\airport_server.exe
```
Then open your browser to:
```
http://localhost:8080
```
*(You can optionally pass a custom port, e.g. `.\backend\airport_server.exe 9090`.)*

### Option B: Compile from Source (Windows / MSYS2 MinGW-w64)
```powershell
# Add MSYS2 compiler to PATH if not already set:
$env:PATH = 'C:\msys64\ucrt64\bin;' + $env:PATH

g++ -std=c++17 -O2 -Wall -Wextra -pthread `
    backend/main.cpp backend/Flight.cpp backend/AirportManager.cpp `
    -o backend/airport_server.exe -lws2_32 -static -lpthread
```

### Option C: Compile from Source (Linux / macOS)
```bash
g++ -std=c++17 -O2 -Wall -Wextra -pthread \
    backend/main.cpp backend/Flight.cpp backend/AirportManager.cpp \
    -o backend/airport_server
./backend/airport_server
```

---

## 4. REST API Endpoints

| Method | Endpoint | Description |
| :--- | :--- | :--- |
| `GET` | `/api/health` | Backend health check |
| `GET` | `/api/dashboard` | Live KPI stats, upcoming schedule, emergency alerts, recent departures & DS log |
| `GET` | `/api/flights` | List / search / filter / sort flights (`q`, `priority`, `status`, `airline`, `destination`, `timeFrom`, `timeTo`, `sortBy`, `sortDir`) |
| `GET` | `/api/flights/:id` | Lookup flight by ID via BST |
| `POST` | `/api/flights` | Register a new flight (auto-ID, validation, duplicate check, CSV persist) |
| `PUT` | `/api/flights/:id` | Update flight details & sync all 4 data structures |
| `DELETE` | `/api/flights/:id` | Delete flight from BST & sync all structures |
| `POST` | `/api/flights/:id/cancel` | Cancel flight & record in `flight_history.txt` |
| `POST` | `/api/flights/:id/emergency` | Promote flight to `EMERGENCY` priority |
| `GET` | `/api/queue` | View FIFO Departure Queue |
| `POST` | `/api/queue/enqueue` | Enqueue flight at rear (`{"id": 1005}`) |
| `POST` | `/api/queue/process` | Dequeue & depart front flight |
| `GET` | `/api/heap` | Min-Heap array & metadata (`size`, `height`, `isValid`, `minFlight`) |
| `POST` | `/api/heap/extract` | Extract highest-priority root flight |
| `POST` | `/api/heap/heapify` | Execute Floyd's bottom-up `buildHeap()` |
| `DELETE` | `/api/heap/:id` | Remove flight from Min-Heap by ID & re-heapify |
| `GET` | `/api/priority-queue` | Priority Queue items ordered by tier + FIFO `sequenceNumber` |
| `POST` | `/api/priority-queue/process` | Dequeue & depart highest-priority flight |
| `GET` | `/api/bst` | BST hierarchy + Inorder, Preorder & Postorder traversals |
| `GET` | `/api/bst/search?id=1008` | BST search returning visited node path & comparison count |
| `DELETE` | `/api/bst/:id` | Delete node from BST (handles 0, 1, and 2 children) |
| `GET` | `/api/history?type=ALL\|DEPARTED\|CANCELLED\|EMERGENCY` | Permanent flight history |
| `GET` | `/api/reports` | Aggregated counts grouped by airline, destination, priority & status |
| `GET` | `/api/logs` | Recent C++ data structure operation logs |

---

## 5. Dashboard Sections (10 Total)

1. **Dashboard** — Dynamic KPIs, emergency banner, status donut chart, upcoming flights, recent departures & live DS operation log.
2. **Flight Management** — Full validated registration/edit form with auto-generated Flight ID + searchable/sortable table.
3. **Schedule Flights** — Priority Queue 3-tier lanes (`EMERGENCY → HIGH → NORMAL`) + FIFO tie-break linked-list order.
4. **Emergency Flights** — Active emergency alerts, staff emergency escalation form & emergency history.
5. **Departure Queue** — Visual FIFO runway pipeline (`FRONT → ... → REAR`) with enqueue/dequeue controls.
6. **Heap Visualization** — Live SVG binary tree + array index view (`heap[0..n-1]`), `Extract Min`, `Heapify`, and `Delete by ID`.
7. **Binary Search Tree** — Live SVG BST tree, ID search with highlighted traversal path & comparison count, deletion, and Inorder / Preorder / Postorder panels.
8. **Flight Search** — Multi-criteria search & time-range filter console.
9. **Flight History** — Filterable history tabs (`All`, `Departed`, `Cancelled`, `Emergency`) with CSV export.
10. **Reports and Statistics** — Dynamic bar charts grouped by airline, destination, priority & status, plus Print Report support.

---

## 6. Key Viva Discussion Points

- **Why keep `flights.txt` saved in BST Preorder?** Inserting keys back in preorder reconstructs the **exact same BST topology** across server restarts instead of degenerating into a skewed linked list.
- **Why implement both `MinHeap` and `PriorityQueue` separately?** `MinHeap` uses a **contiguous array** with `O(log n)` insert and `O(log n)` extract-min, whereas `PriorityQueue` uses a **sorted linked list** with `O(n)` enqueue and `O(1)` dequeue — ideal for comparing space/time trade-offs during viva examination.
- **How is FIFO order preserved for equal priorities?** Every flight receives a monotonically increasing `sequenceNumber` on creation. Both `MinHeap` and `PriorityQueue` use `(priorityRank, sequenceNumber)` as the composite comparison key.
- **How are CSV commas or quotes safely handled?** `Flight::toCsvLine()` and `splitCsvLine()` implement proper RFC-style CSV quoting and unquoting, and `FileHandler::saveFlights()` writes to a temporary file before atomic rename.
