/* =====================================================================
   AeroCommand — Frontend Controller (Pure REST API Client)
   All data structures (MinHeap, BST, PriorityQueue, FIFO Queue) and
   persistence execute strictly in the C++17 backend.
   ===================================================================== */

const API_BASE = window.location.protocol === "file:"
  ? "http://localhost:8080/api"
  : "/api";

const SECTION_META = {
  dashboard: {
    title: "Dashboard",
    subtitle: "Real-time airport departure & priority operations overview",
  },
  flights: {
    title: "Flight Management",
    subtitle: "Register, update, escalate, enqueue, or cancel flights",
  },
  schedule: {
    title: "Schedule Flights",
    subtitle: "Priority Queue dispatch order with FIFO tie-breaking",
  },
  emergency: {
    title: "Emergency Flights",
    subtitle: "Highest-priority alert monitoring & emergency escalation",
  },
  queue: {
    title: "Departure Queue",
    subtitle: "Manual FIFO linked-list queue managing runway departures",
  },
  search: {
    title: "Flight Search",
    subtitle: "Multi-criteria search across ID, airline, route, status & time",
  },
  history: {
    title: "Flight History",
    subtitle: "Permanent CSV log of departures, cancellations & emergencies",
  },
  reports: {
    title: "Reports and Statistics",
    subtitle: "Live aggregated analytics computed by the C++ backend",
  },
};

const state = {
  activeSection: "dashboard",
  activeHistoryType: "ALL",
  lastHistoryRecords: [],
  nextFlightId: 1013,
  modalCallback: null,
  cachedFlights: [],
};

// ---------------- Utility Helpers ----------------

function escapeHtml(value) {
  return String(value ?? "")
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;")
    .replace(/'/g, "&#039;");
}

function showToast(message, type = "info") {
  const stack = document.getElementById("toastStack");
  const el = document.createElement("div");
  el.className = `toast ${type}`;
  el.textContent = message;
  stack.appendChild(el);
  setTimeout(() => {
    el.style.opacity = "0";
    el.style.transform = "translateX(18px)";
    el.style.transition = "all 0.2s ease";
    setTimeout(() => el.remove(), 220);
  }, 3600);
}

function priorityBadge(priority) {
  const p = String(priority || "NORMAL").toUpperCase();
  const cls = p === "EMERGENCY" ? "badge-emergency" : p === "HIGH" ? "badge-high" : "badge-normal";
  const label = p === "EMERGENCY" ? "EMERGENCY" : p === "HIGH" ? "HIGH" : "NORMAL";
  return `<span class="badge ${cls}">${label}</span>`;
}

function statusBadge(status) {
  const s = String(status || "SCHEDULED").toUpperCase();
  const cls =
    s === "DEPARTED" ? "badge-departed"
      : s === "WAITING" ? "badge-waiting"
      : s === "CANCELLED" ? "badge-cancelled"
      : "badge-scheduled";
  return `<span class="badge ${cls}">${s}</span>`;
}

function setBackendStatus(online, ds = null) {
  const dot = document.getElementById("backendDot");
  const txt = document.getElementById("backendStatusText");
  if (online) {
    dot.className = "status-dot live";
    txt.textContent = "C++17 Backend Online";
    if (ds) {
      document.getElementById("miniHeapCount").textContent = ds.minHeapSize;
      document.getElementById("miniBstCount").textContent = ds.bstSize;
      document.getElementById("miniPqCount").textContent = ds.priorityQueueSize;
      document.getElementById("miniQueueCount").textContent = ds.departureQueueSize;
      document.getElementById("badgePQ").textContent = ds.priorityQueueSize;
      document.getElementById("badgeQueue").textContent = ds.departureQueueSize;
    }
  } else {
    dot.className = "status-dot offline";
    txt.textContent = "Backend Disconnected";
  }
}

async function apiRequest(endpoint, options = {}) {
  const url = `${API_BASE}${endpoint}`;
  const config = {
    headers: { "Content-Type": "application/json" },
    ...options,
  };
  try {
    const resp = await fetch(url, config);
    const data = await resp.json().catch(() => ({ ok: false, error: "Invalid server response" }));
    if (!resp.ok || data.ok === false) {
      throw new Error(data.error || `Request failed (${resp.status})`);
    }
    return data;
  } catch (err) {
    if (err.message.includes("Failed to fetch")) {
      setBackendStatus(false);
      throw new Error("Cannot reach C++ backend server. Make sure airport_server.exe is running.");
    }
    throw err;
  }
}

// ---------------- Confirmation Modal ----------------

function openModal({ title, message, confirmText = "Confirm", showInput = false, inputLabel = "Reason", defaultValue = "", onConfirm }) {
  document.getElementById("modalTitle").textContent = title;
  document.getElementById("modalMessage").textContent = message;
  document.getElementById("modalConfirmBtn").textContent = confirmText;

  const wrap = document.getElementById("modalInputWrap");
  const inp = document.getElementById("modalReasonInput");
  if (showInput) {
    wrap.classList.remove("hidden");
    document.getElementById("modalInputLabel").textContent = inputLabel;
    inp.value = defaultValue;
    setTimeout(() => inp.focus(), 60);
  } else {
    wrap.classList.add("hidden");
  }

  state.modalCallback = () => onConfirm(showInput ? inp.value.trim() : "");
  document.getElementById("confirmModal").classList.remove("hidden");
}

function closeModal() {
  document.getElementById("confirmModal").classList.add("hidden");
  state.modalCallback = null;
}

// ---------------- Navigation ----------------

function navigateTo(sectionId) {
  if (!SECTION_META[sectionId]) return;
  state.activeSection = sectionId;

  document.querySelectorAll(".nav-item").forEach((btn) => {
    btn.classList.toggle("active", btn.dataset.section === sectionId);
  });
  document.querySelectorAll(".page-section").forEach((sec) => {
    sec.classList.toggle("active", sec.id === `section-${sectionId}`);
  });

  document.getElementById("pageTitle").textContent = SECTION_META[sectionId].title;
  document.getElementById("pageSubtitle").textContent = SECTION_META[sectionId].subtitle;
  document.getElementById("sidebar").classList.remove("open");

  loadSectionData(sectionId);
}

async function loadSectionData(sectionId = state.activeSection) {
  try {
    // Always refresh dashboard counts silently so sidebar badges stay live
    const dashPromise = loadDashboard(sectionId === "dashboard");
    const tasks = [dashPromise];

    if (sectionId === "flights") tasks.push(loadFlightsManagement());
    else if (sectionId === "schedule") tasks.push(loadPriorityQueue());
    else if (sectionId === "emergency") tasks.push(loadEmergencyView());
    else if (sectionId === "queue") tasks.push(loadDepartureQueue());
    else if (sectionId === "search") tasks.push(runAdvancedSearch());
    else if (sectionId === "history") tasks.push(loadHistory(state.activeHistoryType));
    else if (sectionId === "reports") tasks.push(loadReports());

    await Promise.all(tasks);
  } catch (err) {
    showToast(err.message, "error");
  }
}

// ---------------- 1. Dashboard ----------------

async function loadDashboard(renderFull = true) {
  const data = await apiRequest("/dashboard");
  const { stats, dsStatus, upcoming, emergencyAlerts, recentlyDeparted, recentLogs } = data;
  state.nextFlightId = stats.nextFlightId || state.nextFlightId;

  setBackendStatus(true, dsStatus);
  document.getElementById("badgeEmergency").textContent = stats.emergencyFlights;

  if (!document.getElementById("editFlightId").value) {
    document.getElementById("formFlightIdDisplay").textContent = `#${state.nextFlightId}`;
  }

  if (!renderFull) return;

  document.getElementById("kpiTotalScheduled").textContent = stats.totalScheduled;
  document.getElementById("kpiWaiting").textContent = stats.waitingForDeparture;
  document.getElementById("kpiDeparted").textContent = stats.departed;
  document.getElementById("kpiEmergency").textContent = stats.emergencyFlights;
  document.getElementById("kpiSlots").textContent = stats.availableSlots;
  document.getElementById("kpiSlotsNote").textContent = `Of ${stats.totalDepartureSlots} runway slots`;

  document.getElementById("dashDsHeap").textContent = `Heap: ${dsStatus.minHeapSize}`;
  document.getElementById("dashDsBst").textContent = `BST: ${dsStatus.bstSize}`;
  document.getElementById("dashDsPq").textContent = `PQ: ${dsStatus.priorityQueueSize}`;
  document.getElementById("dashDsQueue").textContent = `FIFO: ${dsStatus.departureQueueSize}`;

  // Emergency banner
  const banner = document.getElementById("dashboardEmergencyBanner");
  if (emergencyAlerts.length > 0) {
    banner.classList.remove("hidden");
    const listStr = emergencyAlerts.map((f) => `${f.flightNumber} (${f.source}→${f.destination})`).join(" · ");
    banner.innerHTML = `
      <div>
        <strong><span class="pulse-dot"></span>${emergencyAlerts.length} Active Emergency Flight Alert${emergencyAlerts.length > 1 ? "s" : ""}</strong>
        <div><span>${escapeHtml(listStr)}</span></div>
      </div>
      <button class="btn btn-outline btn-sm" onclick="navigateTo('emergency')">Open Emergency Console</button>
    `;
  } else {
    banner.classList.add("hidden");
  }

  // Upcoming Table
  const tbody = document.getElementById("dashboardUpcomingBody");
  if (!upcoming.length) {
    tbody.innerHTML = `<tr><td colspan="7" class="empty-state">No upcoming flights scheduled.</td></tr>`;
  } else {
    tbody.innerHTML = upcoming.map((f) => `
      <tr class="${f.priority === "EMERGENCY" ? "row-emergency" : ""}">
        <td class="id-cell">#${f.id}</td>
        <td class="flight-no-cell"><strong>${escapeHtml(f.flightNumber)}</strong><br><small style="color:#64748b">${escapeHtml(f.airline)}</small></td>
        <td class="route-badge">${escapeHtml(f.source)}<span class="route-arrow">→</span>${escapeHtml(f.destination)}</td>
        <td><strong>${escapeHtml(f.departureTime)}</strong> / <span style="color:#64748b">${escapeHtml(f.arrivalTime)}</span></td>
        <td>${priorityBadge(f.priority)}</td>
        <td>${statusBadge(f.status)}</td>
        <td><code>${escapeHtml(f.gate || "-")}</code></td>
      </tr>
    `).join("");
  }

  // Donut Status Summary
  renderStatusDonut(stats);

  // Emergency Alerts List
  const emList = document.getElementById("dashboardEmergencyList");
  if (!emergencyAlerts.length) {
    emList.innerHTML = `<div class="empty-state">No active emergency alerts. All operations normal.</div>`;
  } else {
    emList.innerHTML = emergencyAlerts.map((f) => `
      <div class="alert-item">
        <div class="alert-item-top">
          <span>#${f.id} · ${escapeHtml(f.flightNumber)} (${escapeHtml(f.source)}→${escapeHtml(f.destination)})</span>
          <span class="badge badge-emergency">${escapeHtml(f.gate || "EM-1")}</span>
        </div>
        <p>${escapeHtml(f.emergencyNote || "Priority emergency clearance active.")}</p>
      </div>
    `).join("");
  }

  // Recently Departed
  const recList = document.getElementById("dashboardRecentDeparted");
  if (!recentlyDeparted.length) {
    recList.innerHTML = `<div class="empty-state">No departures recorded yet.</div>`;
  } else {
    recList.innerHTML = recentlyDeparted.map((rec) => `
      <div class="compact-item">
        <div class="compact-item-main">
          <strong>${escapeHtml(rec.flight.flightNumber)} · ${escapeHtml(rec.flight.source)} → ${escapeHtml(rec.flight.destination)}</strong>
          <span>${escapeHtml(rec.flight.airline)} · ${escapeHtml(rec.eventTime)}</span>
        </div>
        ${statusBadge("DEPARTED")}
      </div>
    `).join("");
  }

  // Operation Log
  const logBox = document.getElementById("dashboardOpLog");
  if (!recentLogs.length) {
    logBox.innerHTML = `<div class="empty-state">No operations logged yet.</div>`;
  } else {
    logBox.innerHTML = recentLogs.map((entry) => `
      <div class="op-log-item">
        <div class="op-log-top">
          <span class="op-struct">${escapeHtml(entry.structure)}.${escapeHtml(entry.operation)}()</span>
          <span class="op-time">${escapeHtml(entry.timestamp.split(" ")[1] || entry.timestamp)}</span>
        </div>
        <div style="color:#475569">${escapeHtml(entry.details)}</div>
      </div>
    `).join("");
  }
}

function renderStatusDonut(stats) {
  const scheduledOnly = Math.max(0, stats.totalScheduled - stats.waitingForDeparture);
  const segments = [
    { label: "Scheduled", value: scheduledOnly, color: "#0ea5e9" },
    { label: "Waiting", value: stats.waitingForDeparture, color: "#f59e0b" },
    { label: "Departed", value: stats.departed, color: "#10b981" },
    { label: "Cancelled", value: stats.cancelled, color: "#64748b" },
  ];
  const total = Math.max(1, segments.reduce((s, x) => s + x.value, 0));
  const r = 56;
  const c = 2 * Math.PI * r;
  let offset = 0;

  const circles = segments.map((seg) => {
    const len = (seg.value / total) * c;
    const svg = `<circle cx="79" cy="79" r="${r}" fill="none" stroke="${seg.color}" stroke-width="20"
      stroke-dasharray="${len.toFixed(2)} ${(c - len).toFixed(2)}"
      stroke-dashoffset="${(-offset).toFixed(2)}" transform="rotate(-90 79 79)" />`;
    offset += len;
    return svg;
  }).join("");

  document.getElementById("dashboardDonut").innerHTML = `
    <svg viewBox="0 0 158 158" width="158" height="158">
      <circle cx="79" cy="79" r="${r}" fill="none" stroke="#e2e8f0" stroke-width="20"/>
      ${circles}
      <text x="79" y="75" text-anchor="middle" font-size="24" font-weight="800" fill="#0a1628">${stats.totalManaged}</text>
      <text x="79" y="95" text-anchor="middle" font-size="11" font-weight="600" fill="#64748b">TOTAL FLIGHTS</text>
    </svg>
  `;

  document.getElementById("dashboardStatusLegend").innerHTML = segments.map((seg) => `
    <div class="legend-row">
      <span class="legend-label"><span class="legend-swatch" style="background:${seg.color}"></span>${seg.label}</span>
      <strong>${seg.value}</strong>
    </div>
  `).join("");
}

// ---------------- 2. Flight Management ----------------

async function loadFlightsManagement() {
  const q = document.getElementById("mgmtSearchInput").value.trim();
  const priority = document.getElementById("mgmtPriorityFilter").value;
  const status = document.getElementById("mgmtStatusFilter").value;
  const [sortBy, sortDir] = document.getElementById("mgmtSortSelect").value.split(":");

  const params = new URLSearchParams({ q, priority, status, sortBy, sortDir });
  const data = await apiRequest(`/flights?${params.toString()}`);
  state.cachedFlights = data.flights || [];
  state.nextFlightId = data.nextFlightId || state.nextFlightId;
  document.getElementById("flightsTableCount").textContent = `${data.count} flight${data.count === 1 ? "" : "s"}`;

  if (!document.getElementById("editFlightId").value) {
    document.getElementById("formFlightIdDisplay").textContent = `#${state.nextFlightId}`;
  }

  const tbody = document.getElementById("mgmtFlightsBody");
  if (!state.cachedFlights.length) {
    tbody.innerHTML = `<tr><td colspan="11" class="empty-state">No flights match the current filter criteria.</td></tr>`;
    return;
  }

  tbody.innerHTML = state.cachedFlights.map((f) => {
    const active = f.status === "SCHEDULED" || f.status === "WAITING";
    return `
      <tr class="${f.priority === "EMERGENCY" && active ? "row-emergency" : ""}">
        <td class="id-cell">#${f.id}</td>
        <td class="flight-no-cell"><strong>${escapeHtml(f.flightNumber)}</strong></td>
        <td>${escapeHtml(f.airline)}</td>
        <td class="route-badge">${escapeHtml(f.source)}<span class="route-arrow">→</span>${escapeHtml(f.destination)}</td>
        <td><strong>${escapeHtml(f.departureTime)}</strong></td>
        <td>${escapeHtml(f.arrivalTime)}</td>
        <td>${escapeHtml(f.aircraftType)}</td>
        <td>${priorityBadge(f.priority)}</td>
        <td>${statusBadge(f.status)}</td>
        <td><code>${f.sequenceNumber}</code></td>
        <td>
          <div class="action-btns">
            <button class="btn btn-outline btn-xs" onclick="startEditFlight(${f.id})">Edit</button>
            ${active && f.status === "SCHEDULED" ? `<button class="btn btn-sky btn-xs" onclick="enqueueFlightAction(${f.id})">Queue</button>` : ""}
            ${active && f.priority !== "EMERGENCY" ? `<button class="btn btn-danger-outline btn-xs" onclick="promptMarkEmergency(${f.id}, '${escapeHtml(f.flightNumber)}')">Emergency</button>` : ""}
            ${active ? `<button class="btn btn-outline btn-xs" onclick="promptCancelFlight(${f.id}, '${escapeHtml(f.flightNumber)}')">Cancel</button>` : ""}
            <button class="btn btn-danger-outline btn-xs" onclick="promptDeleteFlight(${f.id}, '${escapeHtml(f.flightNumber)}')">Delete</button>
          </div>
        </td>
      </tr>
    `;
  }).join("");
}

function resetFlightForm() {
  document.getElementById("flightForm").reset();
  document.getElementById("editFlightId").value = "";
  document.getElementById("flightFormTitle").textContent = "Register New Flight";
  document.getElementById("submitFlightBtn").textContent = "Register Flight";
  document.getElementById("cancelEditBtn").classList.add("hidden");
  document.getElementById("formFlightIdDisplay").textContent = `#${state.nextFlightId}`;
  document.getElementById("flightFormError").classList.add("hidden");
}

function startEditFlight(id) {
  const flight = state.cachedFlights.find((f) => f.id === id);
  if (!flight) return;
  navigateTo("flights");
  document.getElementById("editFlightId").value = flight.id;
  document.getElementById("formFlightIdDisplay").textContent = `#${flight.id} (Editing)`;
  document.getElementById("flightFormTitle").textContent = `Update Flight #${flight.id} (${flight.flightNumber})`;
  document.getElementById("submitFlightBtn").textContent = "Save Changes";
  document.getElementById("cancelEditBtn").classList.remove("hidden");
  document.getElementById("flightFormError").classList.add("hidden");

  document.getElementById("fNumber").value = flight.flightNumber;
  document.getElementById("fAirline").value = flight.airline;
  document.getElementById("fSource").value = flight.source;
  document.getElementById("fDest").value = flight.destination;
  document.getElementById("fDepTime").value = flight.departureTime;
  document.getElementById("fArrTime").value = flight.arrivalTime;
  document.getElementById("fAircraft").value = flight.aircraftType;
  document.getElementById("fPriority").value = flight.priority;
  document.getElementById("fStatus").value = flight.status;
  document.getElementById("fGate").value = flight.gate || "";
  document.getElementById("fEmergencyNote").value = flight.emergencyNote || "";

  window.scrollTo({ top: 0, behavior: "smooth" });
}

async function handleFlightFormSubmit(e) {
  e.preventDefault();
  const errEl = document.getElementById("flightFormError");
  errEl.classList.add("hidden");

  const payload = {
    flightNumber: document.getElementById("fNumber").value.trim().toUpperCase(),
    airline: document.getElementById("fAirline").value.trim(),
    source: document.getElementById("fSource").value.trim().toUpperCase(),
    destination: document.getElementById("fDest").value.trim().toUpperCase(),
    departureTime: document.getElementById("fDepTime").value.trim(),
    arrivalTime: document.getElementById("fArrTime").value.trim(),
    aircraftType: document.getElementById("fAircraft").value.trim(),
    priority: document.getElementById("fPriority").value,
    status: document.getElementById("fStatus").value,
    gate: document.getElementById("fGate").value.trim().toUpperCase(),
    emergencyNote: document.getElementById("fEmergencyNote").value.trim(),
  };

  // Client-side pre-validation (backend validates authoritatively too)
  if (!payload.flightNumber || !payload.airline || !payload.source || !payload.destination ||
      !payload.departureTime || !payload.arrivalTime || !payload.aircraftType) {
    errEl.textContent = "Please fill in all required (*) fields.";
    errEl.classList.remove("hidden");
    return;
  }
  if (payload.source === payload.destination) {
    errEl.textContent = "Source and Destination airport codes must be different.";
    errEl.classList.remove("hidden");
    return;
  }

  const editId = document.getElementById("editFlightId").value;
  try {
    const res = editId
      ? await apiRequest(`/flights/${editId}`, { method: "PUT", body: JSON.stringify(payload) })
      : await apiRequest("/flights", { method: "POST", body: JSON.stringify(payload) });

    showToast(res.message, "success");
    resetFlightForm();
    await loadSectionData(state.activeSection);
  } catch (err) {
    errEl.textContent = err.message;
    errEl.classList.remove("hidden");
    showToast(err.message, "error");
  }
}

async function enqueueFlightAction(id) {
  try {
    const res = await apiRequest("/queue/enqueue", {
      method: "POST",
      body: JSON.stringify({ id }),
    });
    showToast(res.message, "success");
    await loadSectionData(state.activeSection);
  } catch (err) {
    showToast(err.message, "error");
  }
}

function promptMarkEmergency(id, flightNumber) {
  openModal({
    title: `Escalate ${flightNumber} to Emergency`,
    message: `Promote Flight #${id} (${flightNumber}) to EMERGENCY priority? Min-Heap and Priority Queue will re-order immediately.`,
    confirmText: "Declare Emergency",
    showInput: true,
    inputLabel: "Emergency Reason / Clearance Note",
    defaultValue: "Priority emergency clearance authorized by staff",
    onConfirm: async (note) => {
      try {
        const res = await apiRequest(`/flights/${id}/emergency`, {
          method: "POST",
          body: JSON.stringify({ note }),
        });
        showToast(res.message, "warning");
        await loadSectionData(state.activeSection);
      } catch (err) {
        showToast(err.message, "error");
      }
    },
  });
}

function promptCancelFlight(id, flightNumber) {
  openModal({
    title: `Cancel Flight ${flightNumber}`,
    message: `Flight #${id} will be removed from Min-Heap, Priority Queue, and Departure Queue, and logged in flight_history.txt.`,
    confirmText: "Cancel Flight",
    showInput: true,
    inputLabel: "Cancellation Reason",
    defaultValue: "Operational delay / airline cancellation",
    onConfirm: async (reason) => {
      try {
        const res = await apiRequest(`/flights/${id}/cancel`, {
          method: "POST",
          body: JSON.stringify({ reason }),
        });
        showToast(res.message, "warning");
        await loadSectionData(state.activeSection);
      } catch (err) {
        showToast(err.message, "error");
      }
    },
  });
}

function promptDeleteFlight(id, flightNumber) {
  openModal({
    title: `Delete Flight ${flightNumber}`,
    message: `Permanently delete Flight #${id} from the Binary Search Tree and synchronize all active data structures?`,
    confirmText: "Delete from BST",
    onConfirm: async () => {
      try {
        const res = await apiRequest(`/flights/${id}`, { method: "DELETE" });
        showToast(res.message, "success");
        await loadSectionData(state.activeSection);
      } catch (err) {
        showToast(err.message, "error");
      }
    },
  });
}

// ---------------- 3. Schedule Flights (Priority Queue) ----------------

async function loadPriorityQueue() {
  const data = await apiRequest("/priority-queue");
  const pq = data.priorityQueue;

  document.getElementById("pqTotalCount").textContent = pq.size;
  document.getElementById("pqEmergencyCount").textContent = pq.emergencyCount;
  document.getElementById("pqHighCount").textContent = pq.highCount;
  document.getElementById("pqNormalCount").textContent = pq.normalCount;

  const tiers = [
    { key: "EMERGENCY", cls: "emergency", title: "Tier 1 · Emergency Flights" },
    { key: "HIGH", cls: "high", title: "Tier 2 · High Priority" },
    { key: "NORMAL", cls: "normal", title: "Tier 3 · Normal Priority" },
  ];

  const lanesEl = document.getElementById("pqLanesContainer");
  lanesEl.innerHTML = tiers.map((tier) => {
    const items = pq.items.filter((x) => x.flight.priority === tier.key);
    return `
      <div class="pq-lane ${tier.cls}">
        <div class="pq-lane-header">
          <span>${tier.title}</span>
          <span>${items.length} flight${items.length === 1 ? "" : "s"}</span>
        </div>
        ${items.length ? items.map((x) => `
          <div class="pq-card">
            <div class="pq-card-top">
              <strong>#${x.flight.id} · ${escapeHtml(x.flight.flightNumber)}</strong>
              <span class="pq-seq">Seq #${x.flight.sequenceNumber}</span>
            </div>
            <div class="pq-card-sub">
              ${escapeHtml(x.flight.source)} → ${escapeHtml(x.flight.destination)} · Dep ${escapeHtml(x.flight.departureTime)} · ${statusBadge(x.flight.status)}
            </div>
          </div>
        `).join("") : `<div class="empty-state" style="padding:18px 8px;">No flights in this tier.</div>`}
      </div>
    `;
  }).join("");

  const tbody = document.getElementById("pqTableBody");
  if (!pq.items.length) {
    tbody.innerHTML = `<tr><td colspan="9" class="empty-state">Priority Queue is empty.</td></tr>`;
    return;
  }

  tbody.innerHTML = pq.items.map((item) => {
    const f = item.flight;
    return `
      <tr class="${item.position === 1 ? "row-emergency" : ""}">
        <td><strong>#${item.position}</strong> ${item.position === 1 ? '<span class="badge badge-emergency">NEXT</span>' : ""}</td>
        <td class="id-cell">#${f.id}</td>
        <td><strong>${escapeHtml(f.flightNumber)}</strong></td>
        <td>${escapeHtml(f.airline)}</td>
        <td class="route-badge">${escapeHtml(f.source)}<span class="route-arrow">→</span>${escapeHtml(f.destination)}</td>
        <td>${escapeHtml(f.departureTime)}</td>
        <td>${priorityBadge(f.priority)}</td>
        <td><code>${f.sequenceNumber}</code></td>
        <td>${statusBadge(f.status)}</td>
      </tr>
    `;
  }).join("");
}

// ---------------- 4. Emergency Flights ----------------

async function loadEmergencyView() {
  const [flightsRes, histRes] = await Promise.all([
    apiRequest("/flights?sortBy=sequence&sortDir=asc"),
    apiRequest("/history?type=EMERGENCY"),
  ]);

  const activeFlights = flightsRes.flights.filter((f) => f.status === "SCHEDULED" || f.status === "WAITING");
  const emergencies = activeFlights.filter((f) => f.priority === "EMERGENCY");
  const candidates = activeFlights.filter((f) => f.priority !== "EMERGENCY");

  const container = document.getElementById("activeEmergencyCards");
  if (!emergencies.length) {
    container.innerHTML = `<div class="empty-state">No active emergency flights. Use the escalation panel to declare an emergency if needed.</div>`;
  } else {
    container.innerHTML = emergencies.map((f) => `
      <div class="em-flight-card">
        <div class="em-flight-top">
          <h3>#${f.id} · ${escapeHtml(f.flightNumber)} (${escapeHtml(f.airline)})</h3>
          ${priorityBadge("EMERGENCY")}
        </div>
        <div class="em-flight-meta">
          <span><strong>Route:</strong> ${escapeHtml(f.source)} → ${escapeHtml(f.destination)}</span>
          <span><strong>Departure:</strong> ${escapeHtml(f.departureTime)}</span>
          <span><strong>Gate:</strong> ${escapeHtml(f.gate || "EM-1")}</span>
          <span><strong>Status:</strong> ${escapeHtml(f.status)}</span>
        </div>
        <div class="em-note-box">${escapeHtml(f.emergencyNote || "Priority clearance authorized.")}</div>
      </div>
    `).join("");
  }

  const select = document.getElementById("escalateFlightSelect");
  if (!candidates.length) {
    select.innerHTML = `<option value="">No non-emergency active flights available</option>`;
  } else {
    select.innerHTML = candidates.map((f) =>
      `<option value="${f.id}">#${f.id} · ${escapeHtml(f.flightNumber)} (${escapeHtml(f.source)}→${escapeHtml(f.destination)}) [${f.priority}]</option>`
    ).join("");
  }

  const tbody = document.getElementById("emergencyHistoryBody");
  if (!histRes.records.length) {
    tbody.innerHTML = `<tr><td colspan="7" class="empty-state">No emergency flight history records found.</td></tr>`;
  } else {
    tbody.innerHTML = histRes.records.map((rec) => `
      <tr>
        <td>${escapeHtml(rec.eventTime)}</td>
        <td class="id-cell">#${rec.flight.id}</td>
        <td><strong>${escapeHtml(rec.flight.flightNumber)}</strong></td>
        <td>${escapeHtml(rec.flight.airline)}</td>
        <td class="route-badge">${escapeHtml(rec.flight.source)}<span class="route-arrow">→</span>${escapeHtml(rec.flight.destination)}</td>
        <td>${statusBadge(rec.flight.status)}</td>
        <td>${escapeHtml(rec.remarks || rec.flight.emergencyNote || "-")}</td>
      </tr>
    `).join("");
  }
}

// ---------------- 5. Departure Queue (FIFO) ----------------

async function loadDepartureQueue() {
  const [queueRes, flightsRes] = await Promise.all([
    apiRequest("/queue"),
    apiRequest("/flights?status=SCHEDULED&sortBy=departuretime&sortDir=asc"),
  ]);

  const q = queueRes.queue;
  document.getElementById("queueSizeDisplay").textContent = q.size;
  document.getElementById("queueFrontDisplay").textContent = q.frontFlight
    ? `#${q.frontFlight.id} ${q.frontFlight.flightNumber}`
    : "Empty";
  document.getElementById("queueRearDisplay").textContent = q.rearFlight
    ? `#${q.rearFlight.id} ${q.rearFlight.flightNumber}`
    : "Empty";

  // Populate Scheduled flights dropdown for enqueue
  const sel = document.getElementById("enqueueFlightSelect");
  if (!flightsRes.flights.length) {
    sel.innerHTML = `<option value="">No scheduled flights available</option>`;
  } else {
    sel.innerHTML = flightsRes.flights.map((f) =>
      `<option value="${f.id}">#${f.id} · ${escapeHtml(f.flightNumber)} (${escapeHtml(f.source)}→${escapeHtml(f.destination)}) ${escapeHtml(f.departureTime)}</option>`
    ).join("");
  }

  // Visual Pipeline
  const pipe = document.getElementById("fifoPipeline");
  if (!q.items.length) {
    pipe.innerHTML = `<div class="empty-state" style="width:100%;">Departure Queue is empty. Add a Scheduled flight to enqueue it at the REAR.</div>`;
  } else {
    pipe.innerHTML = q.items.map((item, idx) => {
      const f = item.flight;
      const isFront = idx === 0;
      const isRear = idx === q.items.length - 1;
      const tag = isFront && isRear ? "FRONT / REAR" : isFront ? "FRONT (NEXT)" : isRear ? "REAR" : `POS #${item.position}`;
      return `
        <div class="fifo-node ${isFront ? "front" : ""} ${isRear ? "rear" : ""}">
          <span class="fifo-tag">${tag}</span>
          <h4>#${f.id} · ${escapeHtml(f.flightNumber)}</h4>
          <p>${escapeHtml(f.source)} → ${escapeHtml(f.destination)} · Dep ${escapeHtml(f.departureTime)}</p>
          <p style="margin-top:6px;">${priorityBadge(f.priority)}</p>
        </div>
        ${idx < q.items.length - 1 ? `<span class="fifo-arrow">→</span>` : ""}
      `;
    }).join("");
  }

  // Table
  const tbody = document.getElementById("departureQueueBody");
  if (!q.items.length) {
    tbody.innerHTML = `<tr><td colspan="9" class="empty-state">No flights currently waiting for departure.</td></tr>`;
    return;
  }
  tbody.innerHTML = q.items.map((item, idx) => {
    const f = item.flight;
    return `
      <tr>
        <td><strong>#${item.position}</strong> ${idx === 0 ? '<span class="badge badge-departed">FRONT</span>' : ""}</td>
        <td class="id-cell">#${f.id}</td>
        <td><strong>${escapeHtml(f.flightNumber)}</strong></td>
        <td>${escapeHtml(f.airline)}</td>
        <td class="route-badge">${escapeHtml(f.source)}<span class="route-arrow">→</span>${escapeHtml(f.destination)}</td>
        <td>${escapeHtml(f.departureTime)}</td>
        <td><code>${escapeHtml(f.gate || "-")}</code></td>
        <td>${priorityBadge(f.priority)}</td>
        <td><button class="btn btn-outline btn-xs" onclick="promptCancelFlight(${f.id}, '${escapeHtml(f.flightNumber)}')">Cancel</button></td>
      </tr>
    `;
  }).join("");
}

// ---------------- 6. Advanced Flight Search ----------------

async function runAdvancedSearch() {
  const params = new URLSearchParams({
    q: document.getElementById("sQuery").value.trim(),
    airline: document.getElementById("sAirline").value.trim(),
    destination: document.getElementById("sDestination").value.trim(),
    status: document.getElementById("sStatus").value,
    priority: document.getElementById("sPriority").value,
    timeFrom: document.getElementById("sTimeFrom").value,
    timeTo: document.getElementById("sTimeTo").value,
    sortBy: "departuretime",
    sortDir: "asc",
  });

  const data = await apiRequest(`/flights?${params.toString()}`);
  document.getElementById("searchResultCount").textContent = `${data.count} result${data.count === 1 ? "" : "s"}`;
  document.getElementById("searchResultHint").textContent = data.count
    ? "Matching flights returned from C++ REST API"
    : "No flights match the entered search criteria";

  const tbody = document.getElementById("searchResultsBody");
  if (!data.flights.length) {
    tbody.innerHTML = `<tr><td colspan="10" class="empty-state">No flights found. Try widening your filters.</td></tr>`;
    return;
  }

  tbody.innerHTML = data.flights.map((f) => `
    <tr class="${f.priority === "EMERGENCY" ? "row-emergency" : ""}">
      <td class="id-cell">#${f.id}</td>
      <td><strong>${escapeHtml(f.flightNumber)}</strong></td>
      <td>${escapeHtml(f.airline)}</td>
      <td><strong>${escapeHtml(f.source)}</strong></td>
      <td><strong>${escapeHtml(f.destination)}</strong></td>
      <td>${escapeHtml(f.departureTime)}</td>
      <td>${escapeHtml(f.arrivalTime)}</td>
      <td>${priorityBadge(f.priority)}</td>
      <td>${statusBadge(f.status)}</td>
      <td><code>${escapeHtml(f.gate || "-")}</code></td>
    </tr>
  `).join("");
}

// ---------------- 9. Flight History ----------------

async function loadHistory(type = "ALL") {
  state.activeHistoryType = type;
  const data = await apiRequest(`/history?type=${encodeURIComponent(type)}`);
  state.lastHistoryRecords = data.records || [];

  const tbody = document.getElementById("historyTableBody");
  if (!state.lastHistoryRecords.length) {
    tbody.innerHTML = `<tr><td colspan="9" class="empty-state">No history records found for this filter.</td></tr>`;
    return;
  }

  tbody.innerHTML = state.lastHistoryRecords.map((rec) => {
    const f = rec.flight;
    const typeCls = rec.recordType === "DEPARTED" ? "badge-departed"
      : rec.recordType === "EMERGENCY" ? "badge-emergency" : "badge-cancelled";
    return `
      <tr>
        <td><span class="badge ${typeCls}">${escapeHtml(rec.recordType)}</span></td>
        <td>${escapeHtml(rec.eventTime)}</td>
        <td class="id-cell">#${f.id}</td>
        <td><strong>${escapeHtml(f.flightNumber)}</strong></td>
        <td>${escapeHtml(f.airline)}</td>
        <td class="route-badge">${escapeHtml(f.source)}<span class="route-arrow">→</span>${escapeHtml(f.destination)}</td>
        <td>${priorityBadge(f.priority)}</td>
        <td>${statusBadge(f.status)}</td>
        <td>${escapeHtml(rec.remarks || f.emergencyNote || "-")}</td>
      </tr>
    `;
  }).join("");
}

function exportHistoryCsv() {
  if (!state.lastHistoryRecords.length) {
    showToast("No history rows to export.", "warning");
    return;
  }
  const header = ["RecordType", "EventTime", "FlightID", "FlightNumber", "Airline", "Source", "Destination", "Priority", "Status", "Remarks"];
  const rows = state.lastHistoryRecords.map((r) => [
    r.recordType, r.eventTime, r.flight.id, r.flight.flightNumber,
    r.flight.airline, r.flight.source, r.flight.destination,
    r.flight.priority, r.flight.status, r.remarks || "",
  ].map((cell) => `"${String(cell).replace(/"/g, '""')}"`).join(","));

  const blob = new Blob([[header.join(","), ...rows].join("\n")], { type: "text/csv;charset=utf-8;" });
  const url = URL.createObjectURL(blob);
  const a = document.createElement("a");
  a.href = url;
  a.download = `flight_history_${state.activeHistoryType.toLowerCase()}.csv`;
  a.click();
  URL.revokeObjectURL(url);
  showToast("History exported to CSV.", "success");
}

// ---------------- 10. Reports & Statistics ----------------

async function loadReports() {
  const data = await apiRequest("/reports");
  const { summary, byAirline, byDestination, byPriority, byStatus } = data;

  document.getElementById("repTotalManaged").textContent = summary.totalManaged;
  document.getElementById("repTotalDeparted").textContent = summary.totalDeparted;
  document.getElementById("repTotalCancelled").textContent = summary.totalCancelled;
  document.getElementById("repTotalEmergency").textContent = summary.totalEmergency;

  renderBarChart("airlineChart", byAirline, "");
  renderBarChart("destinationChart", byDestination, "sky");

  const prioColor = (label) => label === "EMERGENCY" ? "red" : label === "HIGH" ? "amber" : "sky";
  renderBarChart("priorityBreakdown", byPriority, prioColor);

  const statusColor = (label) => label === "DEPARTED" ? "emerald" : label === "WAITING" ? "amber" : label === "CANCELLED" ? "slate" : "sky";
  renderBarChart("statusBreakdown", byStatus, statusColor);
}

function renderBarChart(containerId, items, colorRule) {
  const el = document.getElementById(containerId);
  if (!items || !items.length) {
    el.innerHTML = `<div class="empty-state">No data available.</div>`;
    return;
  }
  const maxVal = Math.max(1, ...items.map((x) => x.count));
  el.innerHTML = items.map((item) => {
    const pct = Math.max(6, Math.round((item.count / maxVal) * 100));
    const cls = typeof colorRule === "function" ? colorRule(item.label) : colorRule;
    return `
      <div class="bar-row">
        <span class="bar-label" title="${escapeHtml(item.label)}">${escapeHtml(item.label)}</span>
        <div class="bar-track"><div class="bar-fill ${cls}" style="width:${pct}%"></div></div>
        <span class="bar-count">${item.count}</span>
      </div>
    `;
  }).join("");
}

// ---------------- Live Clock ----------------

function updateClock() {
  const now = new Date();
  const str = now.toTimeString().slice(0, 8);
  document.getElementById("liveClock").textContent = str;
}

// ---------------- Event Bindings ----------------

document.addEventListener("DOMContentLoaded", () => {
  updateClock();
  setInterval(updateClock, 1000);

  // Sidebar navigation
  document.querySelectorAll(".nav-item").forEach((btn) => {
    btn.addEventListener("click", () => navigateTo(btn.dataset.section));
  });
  document.querySelectorAll("[data-goto]").forEach((btn) => {
    btn.addEventListener("click", () => navigateTo(btn.dataset.goto));
  });

  // Mobile sidebar toggles
  document.getElementById("menuToggle").addEventListener("click", () => {
    document.getElementById("sidebar").classList.add("open");
  });
  document.getElementById("sidebarCloseBtn").addEventListener("click", () => {
    document.getElementById("sidebar").classList.remove("open");
  });

  // Topbar actions
  document.getElementById("refreshBtn").addEventListener("click", () => {
    loadSectionData(state.activeSection);
    showToast("Synchronized with C++ backend.", "info");
  });
  document.getElementById("quickAddFlightBtn").addEventListener("click", () => {
    resetFlightForm();
    navigateTo("flights");
    document.getElementById("fNumber").focus();
  });

  // Flight management form & filters
  document.getElementById("flightForm").addEventListener("submit", handleFlightFormSubmit);
  document.getElementById("cancelEditBtn").addEventListener("click", resetFlightForm);
  document.getElementById("resetFlightFormBtn").addEventListener("click", () => {
    setTimeout(resetFlightForm, 0);
  });

  let mgmtTimer;
  document.getElementById("mgmtSearchInput").addEventListener("input", () => {
    clearTimeout(mgmtTimer);
    mgmtTimer = setTimeout(loadFlightsManagement, 180);
  });
  ["mgmtPriorityFilter", "mgmtStatusFilter", "mgmtSortSelect"].forEach((id) => {
    document.getElementById(id).addEventListener("change", loadFlightsManagement);
  });

  // Priority Queue process
  document.getElementById("pqProcessBtn").addEventListener("click", async () => {
    try {
      const res = await apiRequest("/priority-queue/process", { method: "POST" });
      showToast(res.message, "success");
      await loadSectionData(state.activeSection);
    } catch (err) {
      showToast(err.message, "error");
    }
  });

  // Emergency escalation form & top dispatch
  document.getElementById("escalateForm").addEventListener("submit", async (e) => {
    e.preventDefault();
    const id = parseInt(document.getElementById("escalateFlightSelect").value, 10);
    const note = document.getElementById("escalateReason").value.trim();
    if (!id) {
      showToast("Select a valid active flight to escalate.", "warning");
      return;
    }
    try {
      const res = await apiRequest(`/flights/${id}/emergency`, {
        method: "POST",
        body: JSON.stringify({ note }),
      });
      document.getElementById("escalateReason").value = "";
      showToast(res.message, "warning");
      await loadSectionData(state.activeSection);
    } catch (err) {
      showToast(err.message, "error");
    }
  });

  document.getElementById("dispatchTopEmergencyBtn").addEventListener("click", async () => {
    try {
      const res = await apiRequest("/heap/extract", { method: "POST" });
      showToast(res.message, "success");
      await loadSectionData(state.activeSection);
    } catch (err) {
      showToast(err.message, "error");
    }
  });

  // Departure Queue controls
  document.getElementById("enqueueFlightBtn").addEventListener("click", async () => {
    const id = parseInt(document.getElementById("enqueueFlightSelect").value, 10);
    if (!id) {
      showToast("No scheduled flight selected.", "warning");
      return;
    }
    await enqueueFlightAction(id);
  });

  document.getElementById("dequeueFlightBtn").addEventListener("click", async () => {
    try {
      const res = await apiRequest("/queue/process", { method: "POST" });
      showToast(res.message, "success");
      await loadSectionData(state.activeSection);
    } catch (err) {
      showToast(err.message, "error");
    }
  });

  // Advanced Search
  document.getElementById("advancedSearchForm").addEventListener("submit", (e) => {
    e.preventDefault();
    runAdvancedSearch();
  });
  document.getElementById("sResetBtn").addEventListener("click", () => {
    document.getElementById("advancedSearchForm").reset();
    runAdvancedSearch();
  });

  // History Tabs & CSV Export
  document.querySelectorAll("#historyTabs .tab-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll("#historyTabs .tab-btn").forEach((b) => b.classList.remove("active"));
      btn.classList.add("active");
      loadHistory(btn.dataset.historyType);
    });
  });
  document.getElementById("exportHistoryCsvBtn").addEventListener("click", exportHistoryCsv);

  // Reports print
  document.getElementById("printReportBtn").addEventListener("click", () => window.print());

  // Modal events
  document.getElementById("modalCancelBtn").addEventListener("click", closeModal);
  document.getElementById("modalConfirmBtn").addEventListener("click", () => {
    const cb = state.modalCallback;
    closeModal();
    if (cb) cb();
  });
  document.getElementById("confirmModal").addEventListener("click", (e) => {
    if (e.target.id === "confirmModal") closeModal();
  });

  // Initial load
  loadDashboard(true);
});
