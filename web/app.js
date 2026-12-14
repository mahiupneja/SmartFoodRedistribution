/**
 * Smart Food Redistribution Network - Frontend Logic (Stage 2)
 * Vanilla JavaScript (Zero Frameworks &bull; Zero External Dependencies)
 */
// Smart API Base: uses current origin if running on port 8080, otherwise points to http://localhost:8080
const API_BASE = window.location.port === '8080' ? '' : 'http://localhost:8080';

// Application State Cache
let appState = null;

// DOM Elements
const clockDisplay = document.getElementById('clock-display');
const clockRaw = document.getElementById('clock-raw');
const alertBanner = document.getElementById('alert-banner');

// Stats Elements
const statDonations = document.getElementById('stat-donations');
const statDelivered = document.getElementById('stat-delivered');
const statWasted = document.getElementById('stat-wasted');
const statActiveDeliveries = document.getElementById('stat-active-deliveries');

// Tab Badge Counts
const countDonations = document.getElementById('count-donations');
const countReceivers = document.getElementById('count-receivers');
const countVolunteers = document.getElementById('count-volunteers');
const countDeliveries = document.getElementById('count-deliveries');
const countDonors = document.getElementById('count-donors');
const countLog = document.getElementById('count-log');

// Table Bodies
const tableDonationsBody = document.getElementById('table-donations-body');
const tableReceiversBody = document.getElementById('table-receivers-body');
const tableVolunteersBody = document.getElementById('table-volunteers-body');
const tableDeliveriesBody = document.getElementById('table-deliveries-body');
const tableDonorsBody = document.getElementById('table-donors-body');
const fullEventLog = document.getElementById('full-event-log');
const recentEventsList = document.getElementById('recent-events-list');
const urgentDonationContent = document.getElementById('urgent-donation-content');

// Controls
const customAdvanceInput = document.getElementById('custom-advance-input');
const btnAdvanceCustom = document.getElementById('btn-advance-custom');
const btnAdvanceNext = document.getElementById('btn-advance-next');
const btnResetDemo = document.getElementById('btn-reset-demo');
const btnRefreshLog = document.getElementById('btn-refresh-log');

// ===================================================================
// Helper Utilities
// ===================================================================

// Escapes HTML special characters for safe rendering
function escapeHtml(str) {
  if (str === null || str === undefined) return '';
  return String(str)
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;')
    .replace(/'/g, '&#39;');
}

// Capitalizes first letter of food type for clean UI presentation
function formatFoodType(food) {
  if (!food) return '';
  return food.charAt(0).toUpperCase() + food.slice(1);
}

// Formats simulated time given minutes from T=0 (Day 1, 14:00 start)
function formatSimTime(minutes) {
  const totalMinutes = 14 * 60 + minutes;
  const day = Math.floor(totalMinutes / 1440) + 1;
  const hour = Math.floor((totalMinutes / 60) % 24);
  const min = totalMinutes % 60;
  return `Day ${day}, ${String(hour).padStart(2, '0')}:${String(min).padStart(2, '0')}`;
}

function showAlert(message, type = 'info', autoDismiss = true) {
  alertBanner.className = `alert-banner alert-${type}`;
  alertBanner.innerHTML = `<span>${message}</span><button class="btn btn-sm" onclick="this.parentElement.classList.add('hidden')">&times;</button>`;
  alertBanner.classList.remove('hidden');

  if (autoDismiss) {
    setTimeout(() => {
      alertBanner.classList.add('hidden');
    }, 6000);
  }
}

function formatCountdown(expiryMinutes, currentMinutes) {
  const diff = expiryMinutes - currentMinutes;
  if (diff <= 0) {
    return { text: 'EXPIRED', class: 'countdown-critical', expired: true };
  }
  const hours = Math.floor(diff / 60);
  const mins = diff % 60;
  let text = `in `;
  if (hours > 0) text += `${hours}h `;
  text += `${mins}m`;

  let pillClass = 'countdown-ok';
  if (diff < 60) {
    pillClass = 'countdown-critical';
  } else if (diff < 180) {
    pillClass = 'countdown-warning';
  }

  return { text, class: pillClass, expired: false };
}

function getDonationStatusBadgeClass(status) {
  const s = (status || '').toUpperCase();
  if (s.includes('AVAILABLE')) return 'badge-status-available';
  if (s.includes('PARTIALLY')) return 'badge-status-partially-allocated';
  if (s.includes('FULLY')) return 'badge-status-fully-allocated';
  if (s.includes('WAITING')) return 'badge-status-waiting';
  if (s.includes('EXPIRED')) return 'badge-status-expired';
  return 'badge-info';
}

function getPriorityBadgeClass(priorityText) {
  const p = (priorityText || '').toLowerCase();
  if (p === 'emergency') return 'badge-priority-emergency';
  if (p === 'high') return 'badge-priority-high';
  return 'badge-priority-normal';
}

function getDeliveryStatusBadgeClass(status) {
  const s = (status || '').toUpperCase();
  if (s === 'DELIVERED') return 'badge-delivery-delivered';
  if (s === 'PICKED UP' || s === 'PICKED_UP') return 'badge-delivery-picked-up';
  return 'badge-delivery-assigned';
}

// ===================================================================
// API Communication
// ===================================================================

async function fetchState() {
  try {
    //const res = await fetch('/api/state');
    const res = await fetch(`${API_BASE}/api/state`);
    if (!res.ok) {
      throw new Error(`Failed to load state: HTTP ${res.status}`);
    }
    appState = await res.json();
    renderState(appState);
  } catch (err) {
    console.error('fetchState error:', err);
    showAlert(`Error fetching simulation state: ${err.message}`, 'danger', false);
  }
}

async function fetchLog() {
  try {
    const res = await fetch(`${API_BASE}/api/log`);
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const data = await res.json();
    renderLog(data.log || []);
  } catch (err) {
    console.error('fetchLog error:', err);
  }
}

async function advanceSimulation(minutes) {
  try {
    const res = await fetch(`${API_BASE}/api/advance`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ minutes: parseInt(minutes, 10) })
    });
    const data = await res.json();
    if (!res.ok) {
      showAlert(data.error || 'Failed to advance simulation', 'danger');
      return;
    }

    if (data.events && data.events.length > 0) {
      showAlert(`Advanced ${minutes} mins. ${data.events.length} event(s) occurred:\n${data.events.join(' | ')}`, 'success');
    } else {
      showAlert(`Clock advanced by ${minutes} minutes to ${data.clock.text}`, 'success');
    }

    await fetchState();
    await fetchLog();
  } catch (err) {
    showAlert(`Error advancing clock: ${err.message}`, 'danger');
  }
}

async function advanceToNextEvent() {
  try {
    const res = await fetch(`${API_BASE}/api/advance-next-event`, { method: 'POST' });
    const data = await res.json();
    if (!res.ok) {
      showAlert(data.error || 'No upcoming events scheduled', 'danger');
      return;
    }

    if (data.events && data.events.length > 0) {
      showAlert(`⚡ Jumped to ${data.clock.text}! Event: ${data.events.join('; ')}`, 'success');
    } else {
      showAlert(`Advanced to ${data.clock.text}`, 'info');
    }

    await fetchState();
    await fetchLog();
  } catch (err) {
    showAlert(`Error jumping to next event: ${err.message}`, 'danger');
  }
}

async function resetDemoData() {
  if (!confirm('Are you sure you want to reset simulation to initial demo data?')) {
    return;
  }
  try {
    const res = await fetch(`${API_BASE}/api/reset-demo`, { method: 'POST' });
    const data = await res.json();
    if (!res.ok) {
      showAlert(data.error || 'Failed to reset demo data', 'danger');
      return;
    }
    showAlert('Demo data reset successfully to initial state.', 'success');
    await fetchState();
    await fetchLog();
  } catch (err) {
    showAlert(`Error resetting demo: ${err.message}`, 'danger');
  }
}

// ===================================================================
// Render UI
// ===================================================================

function renderState(state) {
  if (!state) return;

  const currentMinutes = state.clock?.minutes ?? 0;
  const currentFormatted = state.clock?.text ?? 'Day 1, 14:00';

  // 1. Clock
  clockDisplay.textContent = currentFormatted;
  clockRaw.textContent = `T = ${currentMinutes} mins`;

  // 2. Stats
  const stats = state.stats || {};
  statDonations.textContent = stats.totalDonations ?? 0;
  statDelivered.textContent = `${(stats.totalKgDelivered ?? 0).toFixed(1)} kg`;
  statWasted.textContent = `${(stats.totalKgWasted ?? 0).toFixed(1)} kg`;
  statActiveDeliveries.textContent = stats.activeDeliveries ?? 0;

  // 3. Tab Badge Counts
  const donations = state.donations || [];
  const receivers = state.receivers || [];
  const volunteers = state.volunteers || [];
  const deliveries = state.deliveries || [];
  const donors = state.donors || [];

  countDonations.textContent = donations.length;
  countReceivers.textContent = receivers.length;
  countVolunteers.textContent = volunteers.length;
  countDeliveries.textContent = deliveries.length;
  countDonors.textContent = donors.length;

  // Donor Lookup Map
  const donorMap = {};
  donors.forEach(d => {
    donorMap[d.donorID] = d.name;
  });

  // 4. Most Urgent Donation Card
  renderUrgentDonation(donations, currentMinutes, donorMap);

  // 5. Donations Table
  renderDonationsTable(donations, currentMinutes, donorMap);

  // 6. Receivers Table
  renderReceiversTable(receivers);

  // 7. Volunteers Table
  renderVolunteersTable(volunteers, currentMinutes);

  // 8. Deliveries Table
  renderDeliveriesTable(deliveries);

  // 9. Donors Table
  renderDonorsTable(donors);

  // 10. Registration Forms Dropdowns & Previews (Stage 3)
  populateLocationDropdowns(state.validLocations || []);
  populateDonorDropdown(donors);
  updateExpiryPreview();

  // 11. Smart Match & Map (Stage 4)
  populateAllocateDonationDropdown(donations);
  renderMap();

  // 12. Waiting Queue & Auto-Match (Stage 7)
  renderWaitingQueueDashboard(state);
}

function populateLocationDropdowns(locations) {
  if (!locations || locations.length === 0) return;

  const locSelects = [
    document.getElementById('donor-location'),
    document.getElementById('receiver-location'),
    document.getElementById('volunteer-location'),
    document.getElementById('map-from-select'),
    document.getElementById('map-to-select')
  ];

  locSelects.forEach(sel => {
    if (!sel) return;
    const currentVal = sel.value;
    sel.innerHTML = '<option value="">Select location...</option>' +
      locations.map(loc => `<option value="${loc}">${loc}</option>`).join('');
    if (currentVal && locations.includes(currentVal)) {
      sel.value = currentVal;
    }
  });
}

function populateAllocateDonationDropdown(donations) {
  const sel = document.getElementById('allocate-donation-select');
  if (!sel) return;
  const currentVal = sel.value;

  const eligible = (donations || []).filter(
    d => d.status !== 'EXPIRED' && d.status !== 'FULLY ALLOCATED' && d.remainingQty >= 2
  );

  sel.innerHTML = '<option value="">Auto — Most Urgent Donation (Min-Heap)</option>' +
    eligible.map(d =>
      `<option value="${d.donationID}">${d.donationID} — ${formatFoodType(d.foodType)} (${d.remainingQty.toFixed(1)} kg, expires ${d.expiryTimeFormatted})</option>`
    ).join('');

  if (currentVal && eligible.some(d => d.donationID === currentVal)) {
    sel.value = currentVal;
  }
}

function populateDonorDropdown(donors) {
  const donorSel = document.getElementById('donation-donor');
  if (!donorSel) return;
  const currentVal = donorSel.value;
  if (!donors || donors.length === 0) {
    donorSel.innerHTML = '<option value="">No registered donors</option>';
    return;
  }
  donorSel.innerHTML = '<option value="">Select donor...</option>' +
    donors.map(d => `<option value="${d.donorID}">${d.donorID} - ${d.name} (${d.locationId})</option>`).join('');
  if (currentVal && donors.some(d => d.donorID === currentVal)) {
    donorSel.value = currentVal;
  }
}

function updateExpiryPreview() {
  const input = document.getElementById('donation-expiry-mins');
  const preview = document.getElementById('donation-expiry-preview');
  if (!input || !preview) return;

  const mins = parseInt(input.value, 10);
  const currentMinutes = appState?.clock?.minutes ?? 0;
  if (!mins || mins <= 0) {
    preview.textContent = 'Enter minutes > 0 to preview expiry';
    return;
  }

  const expiryTarget = currentMinutes + mins;
  const formatted = formatSimTime(expiryTarget);
  preview.textContent = `Expires: ${formatted} (in ${mins} mins)`;
}

function showFormFeedback(elementId, message, isError = true) {
  const el = document.getElementById(elementId);
  if (!el) return;
  el.className = `form-feedback feedback-${isError ? 'danger' : 'success'}`;
  el.textContent = message;
  el.classList.remove('hidden');
}

function clearFormFeedback(elementId) {
  const el = document.getElementById(elementId);
  if (!el) return;
  el.className = 'form-feedback hidden';
  el.textContent = '';
}

function renderUrgentDonation(donations, currentMinutes, donorMap) {
  // Find urgent active donations (AVAILABLE or PARTIALLY ALLOCATED with remainingQty > 0)
  const activeDonations = donations
    .filter(d => (d.status === 'AVAILABLE' || d.status === 'PARTIALLY ALLOCATED') && d.remainingQty > 0)
    .sort((a, b) => a.expiryTime - b.expiryTime);

  if (activeDonations.length === 0) {
    urgentDonationContent.innerHTML = `
      <div class="urgent-item">
        <p class="text-muted">No active unallocated donations currently in the system.</p>
      </div>`;
    return;
  }

  const urgent = activeDonations[0];
  const cd = formatCountdown(urgent.expiryTime, currentMinutes);
  const donorName = donorMap[urgent.donorID] ? `${donorMap[urgent.donorID]} (${urgent.donorID})` : urgent.donorID;

  urgentDonationContent.innerHTML = `
    <div class="urgent-item">
      <div class="urgent-top-line">
        <div class="urgent-title">${formatFoodType(urgent.foodType)} &bull; ${urgent.remainingQty} kg</div>
        <div class="urgent-countdown">
          ⏳ ${cd.text}
        </div>
      </div>
      <div class="urgent-details-grid">
        <div class="urgent-detail-row">
          <span>Donation ID:</span>
          <span class="font-mono">${urgent.donationID}</span>
        </div>
        <div class="urgent-detail-row">
          <span>Donor:</span>
          <span>${donorName}</span>
        </div>
        <div class="urgent-detail-row">
          <span>Expiry At:</span>
          <span>${urgent.expiryTimeFormatted}</span>
        </div>
        <div class="urgent-detail-row">
          <span>Ready to Eat:</span>
          <span>${urgent.readyToEat ? '✅ Yes' : '❌ Needs Cooking'}</span>
        </div>
      </div>
    </div>`;
}

function renderDonationsTable(donations, currentMinutes, donorMap) {
  if (donations.length === 0) {
    tableDonationsBody.innerHTML = `<tr><td colspan="8" class="text-center text-muted">No food donations registered.</td></tr>`;
    return;
  }

  tableDonationsBody.innerHTML = donations.map(d => {
    const cd = formatCountdown(d.expiryTime, currentMinutes);
    const badgeClass = getDonationStatusBadgeClass(d.status);
    const donorDisplay = donorMap[d.donorID] ? `${donorMap[d.donorID]} <small class="text-muted">(${d.donorID})</small>` : d.donorID;

    return `
      <tr>
        <td class="font-mono">${d.donationID}</td>
        <td>${donorDisplay}</td>
        <td><strong>${formatFoodType(d.foodType)}</strong></td>
        <td>${d.totalQty.toFixed(1)}</td>
        <td><strong>${d.remainingQty.toFixed(1)}</strong></td>
        <td>
          ${d.expiryTimeFormatted}
          <span class="countdown-pill ${cd.class}">${cd.text}</span>
        </td>
        <td>${d.readyToEat ? '<span class="text-success">Yes</span>' : '<span class="text-muted">No</span>'}</td>
        <td><span class="badge ${badgeClass}">${d.status}</span></td>
      </tr>`;
  }).join('');
}

function renderReceiversTable(receivers) {
  if (receivers.length === 0) {
    tableReceiversBody.innerHTML = `<tr><td colspan="8" class="text-center text-muted">No receivers registered.</td></tr>`;
    return;
  }

  tableReceiversBody.innerHTML = receivers.map(r => {
    const pClass = getPriorityBadgeClass(r.needPriorityText);
    const progressPct = r.requiredQty > 0 ? Math.max(0, Math.min(100, Math.round(((r.requiredQty - r.remainingNeedQty) / r.requiredQty) * 100))) : 0;

    return `
      <tr>
        <td class="font-mono">${r.receiverID}</td>
        <td><strong>${r.name}</strong></td>
        <td><span class="badge badge-info">${r.receiverType}</span></td>
        <td><span class="font-mono">${r.locationId}</span></td>
        <td><strong>${formatFoodType(r.foodType)}</strong></td>
        <td>
          <strong>${r.remainingNeedQty.toFixed(1)}</strong> / ${r.requiredQty.toFixed(1)} kg
          <small class="text-muted">(${progressPct}% fulfilled)</small>
        </td>
        <td><span class="badge ${pClass}">${r.needPriorityText || 'Normal'}</span></td>
        <td>${r.phone}</td>
      </tr>`;
  }).join('');
}

function renderVolunteersTable(volunteers, currentMinutes) {
  if (volunteers.length === 0) {
    tableVolunteersBody.innerHTML = `<tr><td colspan="6" class="text-center text-muted">No volunteers registered.</td></tr>`;
    return;
  }

  tableVolunteersBody.innerHTML = volunteers.map(v => {
    const isAvail = v.isAvailable ?? (v.freeAt <= currentMinutes);
    const availBadge = isAvail
      ? `<span class="badge badge-available">Available</span>`
      : `<span class="badge badge-busy">Busy</span>`;

    return `
      <tr>
        <td class="font-mono">${v.volunteerID}</td>
        <td><strong>${v.name}</strong></td>
        <td>${v.phone}</td>
        <td><span class="font-mono">${v.currentLocation}</span></td>
        <td>${availBadge}</td>
        <td>${v.freeAtFormatted || 'Immediate'}</td>
      </tr>`;
  }).join('');
}

function renderDeliveriesTable(deliveries) {
  if (deliveries.length === 0) {
    tableDeliveriesBody.innerHTML = `<tr><td colspan="8" class="text-center text-muted">No deliveries created yet. Deliveries will appear when donations are allocated.</td></tr>`;
    return;
  }

  tableDeliveriesBody.innerHTML = deliveries.map(d => {
    const s = (d.status || '').toUpperCase();
    const badgeClass = getDeliveryStatusBadgeClass(s);

    // Timeline step statuses
    const isAssigned = true;
    const isPickedUp = (s === 'PICKED UP' || s === 'DELIVERED');
    const isDelivered = (s === 'DELIVERED');

    return `
      <tr class="clickable-row" data-delivery-id="${d.deliveryID}" title="Click to highlight route on Map">
        <td class="font-mono"><strong>${d.deliveryID}</strong></td>
        <td class="font-mono">${d.donationID}</td>
        <td class="font-mono">${d.receiverID}</td>
        <td class="font-mono">${d.volunteerID}</td>
        <td><strong>${d.qty.toFixed(1)} kg</strong></td>
        <td><span class="badge ${badgeClass}">${d.status}</span></td>
        <td>
          <div class="delivery-timeline">
            <span class="timeline-step ${isAssigned ? (isPickedUp ? 'completed' : 'active') : ''}">
              <span class="timeline-circle"></span> Assigned
            </span>
            <span class="timeline-bar ${isPickedUp ? 'completed' : ''}"></span>
            <span class="timeline-step ${isPickedUp ? (isDelivered ? 'completed' : 'active') : ''}">
              <span class="timeline-circle"></span> Picked Up
            </span>
            <span class="timeline-bar ${isDelivered ? 'completed' : ''}"></span>
            <span class="timeline-step ${isDelivered ? 'completed' : ''}">
              <span class="timeline-circle"></span> Delivered
            </span>
          </div>
        </td>
        <td>
          <small>
            Pickup: ${d.pickupTimeFormatted}<br>
            Complete: ${d.completionTimeFormatted}
          </small>
        </td>
      </tr>`;
  }).join('');
}

function renderDonorsTable(donors) {
  if (donors.length === 0) {
    tableDonorsBody.innerHTML = `<tr><td colspan="4" class="text-center text-muted">No donors registered.</td></tr>`;
    return;
  }

  tableDonorsBody.innerHTML = donors.map(d => `
    <tr>
      <td class="font-mono">${d.donorID}</td>
      <td><strong>${d.name}</strong></td>
      <td>${d.phone}</td>
      <td><span class="font-mono">${d.locationId}</span></td>
    </tr>
  `).join('');
}

function renderLog(logEntries) {
  countLog.textContent = logEntries.length;

  // 1. Dashboard Mini Feed (last 5)
  if (logEntries.length === 0) {
    recentEventsList.innerHTML = `<div class="text-muted">No events recorded yet.</div>`;
    fullEventLog.innerHTML = `<div class="text-muted">No events logged yet.</div>`;
    return;
  }

  const lastFive = logEntries.slice(-5).reverse();
  recentEventsList.innerHTML = lastFive.map(entry => {
    const parts = entry.split(' | ');
    const time = parts[0] || '';
    const msg = parts.slice(1).join(' | ');
    return `
      <div class="event-item-mini">
        <span class="event-time-badge">${time}</span>
        <span>${msg}</span>
      </div>`;
  }).join('');

  // 2. Full Event Log Tab
  const reversedLog = logEntries.slice().reverse();
  fullEventLog.innerHTML = reversedLog.map(entry => {
    const parts = entry.split(' | ');
    const time = parts[0] || '';
    const msg = parts.slice(1).join(' | ');

    let entryClass = '';
    if (msg.includes('EXPIRED') || msg.includes('expired')) {
      entryClass = 'log-expiry';
    } else if (msg.includes('delivered') || msg.includes('DELIVERED')) {
      entryClass = 'log-delivered';
    } else if (msg.includes('picked up') || msg.includes('PICKED UP')) {
      entryClass = 'log-pickup';
    }

    return `
      <div class="log-entry ${entryClass}">
        <span class="log-time">${time}</span>
        <span class="log-msg">${msg}</span>
      </div>`;
  }).join('');
}

// ===================================================================
// Event Listeners & Tab Switching
// ===================================================================

document.addEventListener('DOMContentLoaded', () => {
  // Tab Switching
  const tabButtons = document.querySelectorAll('.tab-btn');
  tabButtons.forEach(btn => {
    btn.addEventListener('click', () => {
      tabButtons.forEach(b => b.classList.remove('active'));
      document.querySelectorAll('.tab-pane').forEach(p => p.classList.remove('active'));

      btn.classList.add('active');
      const targetId = btn.getAttribute('data-tab');
      const targetPane = document.getElementById(targetId);
      if (targetPane) {
        targetPane.classList.add('active');
      }
    });
  });

  // Quick Advance Buttons (+15, +30, +60)
  document.querySelectorAll('.btn-advance-quick').forEach(btn => {
    btn.addEventListener('click', () => {
      const mins = parseInt(btn.getAttribute('data-minutes'), 10);
      if (mins > 0) advanceSimulation(mins);
    });
  });

  // Custom Advance
  btnAdvanceCustom.addEventListener('click', () => {
    const mins = parseInt(customAdvanceInput.value, 10);
    if (!mins || mins <= 0) {
      showAlert('Please enter a positive number of minutes.', 'danger');
      return;
    }
    advanceSimulation(mins);
  });

  // Jump to Next Event
  btnAdvanceNext.addEventListener('click', () => {
    advanceToNextEvent();
  });

  // Reset Demo Data
  btnResetDemo.addEventListener('click', () => {
    resetDemoData();
  });

  // Refresh Log
  btnRefreshLog.addEventListener('click', () => {
    fetchLog();
  });

  // ===================================================================
  // Stage 3: Registration Forms Submit Handlers & Expiry Quick Buttons
  // ===================================================================

  // 1. Expiry minutes live preview & quick buttons (+60m, +120m, +300m)
  const donationExpiryInput = document.getElementById('donation-expiry-mins');
  if (donationExpiryInput) {
    donationExpiryInput.addEventListener('input', updateExpiryPreview);
  }

  document.querySelectorAll('.btn-expiry-quick').forEach(btn => {
    btn.addEventListener('click', () => {
      const mins = btn.getAttribute('data-mins');
      if (donationExpiryInput && mins) {
        donationExpiryInput.value = mins;
        updateExpiryPreview();
      }
    });
  });

  // 2. Donor Registration Form
  const formDonor = document.getElementById('form-register-donor');
  const btnSubmitDonor = document.getElementById('btn-submit-donor');
  if (formDonor && btnSubmitDonor) {
    formDonor.addEventListener('submit', async (e) => {
      e.preventDefault();
      clearFormFeedback('donor-feedback');
      btnSubmitDonor.disabled = true;
      const originalText = btnSubmitDonor.textContent;
      btnSubmitDonor.textContent = 'Registering...';

      const payload = {
        name: document.getElementById('donor-name').value.trim(),
        phone: document.getElementById('donor-phone').value.trim(),
        locationId: document.getElementById('donor-location').value
      };

      try {
        const res = await fetch(`${API_BASE}/api/donors`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify(payload)
        });
        const data = await res.json();
        if (!res.ok) {
          showFormFeedback('donor-feedback', data.error || 'Failed to register donor.', true);
          return;
        }

        formDonor.reset();
        showAlert(`🎉 Successfully registered Donor "${data.name}" with generated ID: ${data.donorID}`, 'success');
        await fetchState();
        await fetchLog();
      } catch (err) {
        showFormFeedback('donor-feedback', `Network error: ${err.message}`, true);
      } finally {
        btnSubmitDonor.disabled = false;
        btnSubmitDonor.textContent = originalText;
      }
    });
  }

  // 3. Receiver Registration Form
  const formReceiver = document.getElementById('form-register-receiver');
  const btnSubmitReceiver = document.getElementById('btn-submit-receiver');
  if (formReceiver && btnSubmitReceiver) {
    formReceiver.addEventListener('submit', async (e) => {
      e.preventDefault();
      clearFormFeedback('receiver-feedback');
      btnSubmitReceiver.disabled = true;
      const originalText = btnSubmitReceiver.textContent;
      btnSubmitReceiver.textContent = 'Registering...';

      const payload = {
        type: document.getElementById('receiver-type').value,
        priority: parseInt(document.getElementById('receiver-priority').value, 10),
        name: document.getElementById('receiver-name').value.trim(),
        phone: document.getElementById('receiver-phone').value.trim(),
        locationId: document.getElementById('receiver-location').value,
        foodType: document.getElementById('receiver-food-type').value.trim(),
        requiredQty: parseFloat(document.getElementById('receiver-qty').value)
      };

      try {
        const res = await fetch(`${API_BASE}/api/receivers`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify(payload)
        });
        const data = await res.json();
        if (!res.ok) {
          showFormFeedback('receiver-feedback', data.error || 'Failed to register receiver.', true);
          return;
        }

        formReceiver.reset();
        showAlert(`🎉 Successfully registered Receiver "${data.name}" (${data.receiverType}) with ID: ${data.receiverID}`, 'success');
        await fetchState();
        await fetchLog();
      } catch (err) {
        showFormFeedback('receiver-feedback', `Network error: ${err.message}`, true);
      } finally {
        btnSubmitReceiver.disabled = false;
        btnSubmitReceiver.textContent = originalText;
      }
    });
  }

  // 4. Volunteer Registration Form
  const formVolunteer = document.getElementById('form-register-volunteer');
  const btnSubmitVolunteer = document.getElementById('btn-submit-volunteer');
  if (formVolunteer && btnSubmitVolunteer) {
    formVolunteer.addEventListener('submit', async (e) => {
      e.preventDefault();
      clearFormFeedback('volunteer-feedback');
      btnSubmitVolunteer.disabled = true;
      const originalText = btnSubmitVolunteer.textContent;
      btnSubmitVolunteer.textContent = 'Registering...';

      const payload = {
        name: document.getElementById('volunteer-name').value.trim(),
        phone: document.getElementById('volunteer-phone').value.trim(),
        locationId: document.getElementById('volunteer-location').value
      };

      try {
        const res = await fetch(`${API_BASE}/api/volunteers`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify(payload)
        });
        const data = await res.json();
        if (!res.ok) {
          showFormFeedback('volunteer-feedback', data.error || 'Failed to register volunteer.', true);
          return;
        }

        formVolunteer.reset();
        showAlert(`🎉 Successfully registered Volunteer "${data.name}" with ID: ${data.volunteerID}`, 'success');
        await fetchState();
        await fetchLog();
      } catch (err) {
        showFormFeedback('volunteer-feedback', `Network error: ${err.message}`, true);
      } finally {
        btnSubmitVolunteer.disabled = false;
        btnSubmitVolunteer.textContent = originalText;
      }
    });
  }

  // 5. Donation Registration Form
  const formDonation = document.getElementById('form-register-donation');
  const btnSubmitDonation = document.getElementById('btn-submit-donation');
  if (formDonation && btnSubmitDonation) {
    formDonation.addEventListener('submit', async (e) => {
      e.preventDefault();
      clearFormFeedback('donation-feedback');
      btnSubmitDonation.disabled = true;
      const originalText = btnSubmitDonation.textContent;
      btnSubmitDonation.textContent = 'Registering...';

      const payload = {
        donorID: document.getElementById('donation-donor').value,
        foodType: document.getElementById('donation-food-type').value.trim(),
        quantity: parseFloat(document.getElementById('donation-qty').value),
        expiryMinutes: parseInt(document.getElementById('donation-expiry-mins').value, 10),
        readyToEat: document.getElementById('donation-ready-to-eat').checked
      };

      try {
        const res = await fetch(`${API_BASE}/api/donations`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify(payload)
        });
        const data = await res.json();
        if (!res.ok) {
          showFormFeedback('donation-feedback', data.error || 'Failed to register donation.', true);
          return;
        }

        formDonation.reset();
        if (donationExpiryInput) {
          donationExpiryInput.value = 180;
        }
        updateExpiryPreview();
        showAlert(`🎉 Successfully registered Food Donation "${formatFoodType(data.foodType)}" (${data.totalQty} kg) with ID: ${data.donationID}`, 'success');
        await fetchState();
        await fetchLog();
      } catch (err) {
        showFormFeedback('donation-feedback', `Network error: ${err.message}`, true);
      } finally {
        btnSubmitDonation.disabled = false;
        btnSubmitDonation.textContent = originalText;
      }
    });
  }

  // ===================================================================
  // Stage 4: Smart Match & Map Event Listeners
  // ===================================================================

  const btnAllocateSmart = document.getElementById('btn-allocate-smart');
  if (btnAllocateSmart) {
    btnAllocateSmart.addEventListener('click', runSmartMatch);
  }

  const btnFindRoute = document.getElementById('btn-find-route');
  if (btnFindRoute) {
    btnFindRoute.addEventListener('click', () => {
      const from = document.getElementById('map-from-select')?.value;
      const to = document.getElementById('map-to-select')?.value;
      if (!from || !to) {
        showAlert('Please select both From and To locations.', 'danger');
        return;
      }
      findAndHighlightRoute(from, to);
    });
  }

  const btnClearRoute = document.getElementById('btn-clear-route');
  if (btnClearRoute) {
    btnClearRoute.addEventListener('click', () => {
      highlightedMapState = { pickupEdges: new Set(), deliveryEdges: new Set(), highlightNodes: new Set() };
      const info = document.getElementById('map-route-info');
      if (info) info.classList.add('hidden');
      renderMap();
    });
  }

  // Clicking a delivery row highlights its volunteer -> donor -> receiver route on the Map
  if (tableDeliveriesBody) {
    tableDeliveriesBody.addEventListener('click', (e) => {
      const row = e.target.closest('tr[data-delivery-id]');
      if (!row) return;
      const deliveryId = row.getAttribute('data-delivery-id');
      if (deliveryId) {
        highlightDeliveryRoute(deliveryId);
      }
    });
  }

  // Stage 7: Auto-Match toggle & Retry now button
  const toggleAutoMatch = document.getElementById('toggle-automatch');
  if (toggleAutoMatch) {
    toggleAutoMatch.addEventListener('change', async () => {
      try {
        const res = await fetch(`${API_BASE}/api/settings`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ autoMatch: toggleAutoMatch.checked })
        });
        const data = await res.json();
        if (!res.ok) {
          throw new Error(data.error || `HTTP ${res.status}`);
        }
        showAlert(`Auto-match turned ${toggleAutoMatch.checked ? 'ON' : 'OFF'}.`, 'info');
        await fetchState();
        await fetchLog();
      } catch (err) {
        showAlert(`Failed to update auto-match setting: ${err.message}`, 'danger', false);
        toggleAutoMatch.checked = !toggleAutoMatch.checked;
      }
    });
  }

  const btnRetryWaiting = document.getElementById('btn-retry-waiting');
  if (btnRetryWaiting) {
    btnRetryWaiting.addEventListener('click', async () => {
      try {
        const res = await fetch(`${API_BASE}/api/retry-waiting`, { method: 'POST' });
        const data = await res.json();
        if (!res.ok) {
          throw new Error(data.error || `HTTP ${res.status}`);
        }
        const count = (data.deliveriesCreated || []).length;
        showAlert(data.message || `Retry finished (${count} delivery created).`, count > 0 ? 'success' : 'info');
        await fetchState();
        await fetchLog();
      } catch (err) {
        showAlert(`Error retrying waiting queue: ${err.message}`, 'danger', false);
      }
    });
  }

  // Initial Load
  fetchGraph();
  fetchState();
  fetchLog();
});

// ===================================================================
// Stage 4: Smart Match & SVG Map Implementation
// ===================================================================

// Fixed, hand-chosen coordinates for L001-L010
const NODE_COORDS = {
  L001: { x: 90,  y: 120 },
  L002: { x: 230, y: 80  },
  L003: { x: 230, y: 230 },
  L004: { x: 390, y: 90  },
  L005: { x: 390, y: 250 },
  L006: { x: 550, y: 90  },
  L007: { x: 550, y: 260 },
  L008: { x: 690, y: 175 },
  L009: { x: 780, y: 260 },
  L010: { x: 780, y: 375 }
};

let graphData = null;
let highlightedMapState = {
  pickupEdges: new Set(),
  deliveryEdges: new Set(),
  highlightNodes: new Set()
};

function edgeKey(a, b) {
  return a < b ? `${a}-${b}` : `${b}-${a}`;
}

function pathToEdgeSet(path) {
  const s = new Set();
  if (!Array.isArray(path)) return s;
  for (let i = 0; i < path.length - 1; i++) {
    s.add(edgeKey(path[i], path[i + 1]));
  }
  return s;
}

async function fetchGraph() {
  try {
    const res = await fetch(`${API_BASE}/api/graph`);
    if (!res.ok) return;
    graphData = await res.json();
    renderMap();
  } catch (err) {
    console.error('fetchGraph error:', err);
  }
}

async function runSmartMatch() {
  const btn = document.getElementById('btn-allocate-smart');
  const select = document.getElementById('allocate-donation-select');
  const container = document.getElementById('smart-match-results');
  if (!btn || !container) return;

  btn.disabled = true;
  const originalText = btn.textContent;
  btn.textContent = 'Allocating...';

  const selectedId = select ? select.value : '';
  const payload = selectedId ? { donationID: selectedId } : {};

  try {
    const res = await fetch(`${API_BASE}/api/allocate`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(payload) 
    });
    const data = await res.json();
    if (!res.ok) {
      showAlert(data.error || 'Allocation failed.', 'danger');
      return;
    }

    renderSmartMatchTrace(data);
    const hasDeliveries = (data.deliveriesCreated || []).length > 0;
    const isExpiryMsg = data.message && (
      data.message.includes('Food will expire') ||
      data.message.toLowerCase().includes('expire')
    );
    const alertType = hasDeliveries ? 'success' : (isExpiryMsg ? 'danger' : 'warning');
    showAlert(data.message || 'Allocation completed.', alertType);
    await fetchState();
    await fetchLog();
  } catch (err) {
    showAlert(`Error running Smart Match: ${err.message}`, 'danger');
  } finally {
    btn.disabled = false;
    btn.textContent = originalText;
  }
}

function renderSmartMatchTrace(data) {
  const container = document.getElementById('smart-match-results');
  if (!container) return;

  if (!data.eligible && (!data.rounds || data.rounds.length === 0)) {
    container.innerHTML = `
      <div class="card">
        <div class="card-header">
          <h3>ℹ️ No Eligible Donation</h3>
        </div>
        <p style="padding: 0.75rem 0;">${escapeHtml(data.message || 'No eligible donations found.')}</p>
      </div>`;
    return;
  }

  const deliveriesCount = (data.deliveriesCreated || []).length;
  const isExpiryFailure = !deliveriesCount && data.message && (
    data.message.includes('Food will expire') || data.message.toLowerCase().includes('expire')
  );
  const badgeClass = deliveriesCount > 0 
    ? 'badge-status-available' 
    : (isExpiryFailure ? 'badge-priority-emergency' : 'badge-info');
  const badgeText = deliveriesCount > 0 
    ? (data.status || 'ALLOCATED') 
    : (isExpiryFailure ? 'DELIVERY INFEASIBLE (EXPIRY)' : (data.status || 'UNALLOCATED'));

  let html = `
    <div class="card">
      <div class="card-header">
        <h3>📦 Chosen Donation: ${escapeHtml(data.donationID)}</h3>
        <span class="badge ${badgeClass}">${escapeHtml(badgeText)}</span>
      </div>
      <div class="trace-summary-grid">
        <div class="trace-stat-box">
          <div class="trace-stat-label">Food Type</div>
          <div class="trace-stat-val">${formatFoodType(data.foodType || '')}</div>
        </div>
        <div class="trace-stat-box">
          <div class="trace-stat-label">Donor</div>
          <div class="trace-stat-val">${escapeHtml(data.donorID || '-')}</div>
        </div>
        <div class="trace-stat-box">
          <div class="trace-stat-label">Starting Qty</div>
          <div class="trace-stat-val">${Number(data.initialQty ?? 0).toFixed(1)} kg</div>
        </div>
        <div class="trace-stat-box">
          <div class="trace-stat-label">Deliveries Created</div>
          <div class="trace-stat-val">${deliveriesCount}</div>
        </div>
        <div class="trace-stat-box">
          <div class="trace-stat-label">Leftover Qty</div>
          <div class="trace-stat-val">${Number(data.leftoverKg ?? 0).toFixed(1)} kg</div>
        </div>
      </div>
    </div>`;

  (data.rounds || []).forEach(r => {
    const skippedHtml = (r.skipped && r.skipped.length > 0)
      ? `<div style="margin-top: 0.5rem;">
           <strong style="font-size: 0.85rem;">Skipped Receivers:</strong>
           <div class="skipped-list">
             ${r.skipped.map(s => {
               const isExpiry = s.reason && (
                 s.reason.includes('Food will expire') ||
                 s.reason.toLowerCase().includes('expire')
               );
               const pillClass = isExpiry ? 'skipped-pill skipped-pill-danger' : 'skipped-pill';
               const icon = isExpiry ? '⚠️ ' : '';
               return `<span class="${pillClass}"><strong>${escapeHtml(s.receiverID)}</strong> (${escapeHtml(s.receiverName)}): ${icon}${escapeHtml(s.reason)}</span>`;
             }).join('')}
           </div>
         </div>`
      : '';

    const selectedReceiverId = r.selectedReceiverID || r.winnerReceiverID;

    const candidatesHtml = (r.candidates && r.candidates.length > 0)
      ? `<div style="margin-top: 0.75rem;">
           <strong style="font-size: 0.85rem;">Candidates Evaluated:</strong>
           <div class="candidate-grid">
             ${r.candidates.map(c => {
               const isSelected = c.receiverID === selectedReceiverId;
               return `
                 <div class="candidate-card ${isSelected ? 'candidate-selected-match' : ''}">
                   <div class="candidate-header">
                     <strong>${escapeHtml(c.receiverID)} — ${escapeHtml(c.receiverName)}</strong>
                     ${isSelected ? '<span class="badge badge-available">SELECTED MATCH</span>' : `<span class="badge badge-info">${escapeHtml(c.receiverType)}</span>`}
                   </div>
                   <div style="font-size: 0.82rem; color: var(--text-secondary);">
                     Distance: <strong>${c.distanceKm} km</strong> &bull; Volunteer: <strong>${escapeHtml(c.volunteerID)}</strong> (${c.travelMinutes} min)
                   </div>
                   <div class="score-breakdown-list">
                     <div class="score-row"><span>Priority (40%):</span><span>${c.score.priority.toFixed(3)}</span></div>
                     <div class="score-row"><span>Quantity Fit (35%):</span><span>${c.score.quantityFit.toFixed(3)}</span></div>
                     <div class="score-row"><span>Closeness (25%):</span><span>${c.score.closeness.toFixed(3)}</span></div>
                     <div class="score-row score-final"><span>Final Score:</span><span>${c.score.final.toFixed(3)}</span></div>
                   </div>
                 </div>`;
             }).join('')}
           </div>
         </div>`
      : '';

    const noteHtml = r.note
      ? `<div class="form-feedback ${r.note.includes('Food will expire') || r.note.toLowerCase().includes('expire') ? 'feedback-danger feedback-expiry' : 'feedback-warning'}" style="margin-top: 0.75rem; margin-bottom: 0;">
           <strong>⚠️ Allocation Notice:</strong> ${escapeHtml(r.note)}
         </div>`
      : '';

    const deliveryHtml = r.delivery
      ? `<div class="delivery-created-box">
           ✅ <strong>Delivery ${escapeHtml(r.delivery.deliveryID)}</strong> created:
           <strong>${r.delivery.qty.toFixed(1)} kg</strong> to <strong>${escapeHtml(r.delivery.receiverName)}</strong> (${escapeHtml(r.delivery.receiverID)})
           via <strong>${escapeHtml(r.delivery.volunteerID)}</strong> &bull;
           Pickup: ${escapeHtml(r.delivery.pickupTimeFormatted)} (min ${r.delivery.pickupTime}) &bull;
           Complete: ${escapeHtml(r.delivery.completionTimeFormatted)} (min ${r.delivery.completionTime})
         </div>`
      : noteHtml;

    html += `
      <div class="card round-card">
        <div class="card-header">
          <h3>Round ${r.round}</h3>
          <span class="text-muted">Remaining before round: ${Number(r.remainingDonationQty).toFixed(1)} kg</span>
        </div>
        ${skippedHtml}
        ${candidatesHtml}
        ${deliveryHtml}
      </div>`;
  });

  container.innerHTML = html;
}

async function findAndHighlightRoute(from, to) {
  try {
    const res = await fetch(`${API_BASE}/api/distance?from=${encodeURIComponent(from)}&to=${encodeURIComponent(to)}`);
    const data = await res.json();
    if (!res.ok) {
      showAlert(data.error || 'Could not compute route.', 'danger');
      return;
    }

    highlightedMapState = {
      pickupEdges: pathToEdgeSet(data.path),
      deliveryEdges: new Set(),
      highlightNodes: new Set(data.path || [])
    };

    const info = document.getElementById('map-route-info');
    if (info) {
      info.innerHTML = `<strong>Shortest Path (${data.from} → ${data.to}):</strong> ${(data.path || []).join(' → ')} &bull; <strong>Distance:</strong> ${data.distance} km &bull; <strong>Est. Travel:</strong> ${data.travelMinutes} mins`;
      info.classList.remove('hidden');
    }

    renderMap();
  } catch (err) {
    showAlert(`Error finding route: ${err.message}`, 'danger');
  }
}

async function highlightDeliveryRoute(deliveryId) {
  if (!appState) return;
  const delivery = (appState.deliveries || []).find(d => d.deliveryID === deliveryId);
  if (!delivery) return;

  const donation = (appState.donations || []).find(f => f.donationID === delivery.donationID);
  const donor = donation ? (appState.donors || []).find(dn => dn.donorID === donation.donorID) : null;
  const receiver = (appState.receivers || []).find(r => r.receiverID === delivery.receiverID);
  const volunteer = (appState.volunteers || []).find(v => v.volunteerID === delivery.volunteerID);

  if (!donor || !receiver || !volunteer) {
    showAlert(`Missing location details for delivery ${deliveryId}.`, 'danger');
    return;
  }

  try {
    const [pickupRes, deliveryRes] = await Promise.all([
      fetch(`${API_BASE}/api/distance?from=${encodeURIComponent(volunteer.currentLocation)}&to=${encodeURIComponent(donor.locationId)}`),
      fetch(`${API_BASE}/api/distance?from=${encodeURIComponent(donor.locationId)}&to=${encodeURIComponent(receiver.locationId)}`)
    ]);

    const pickupData = await pickupRes.json();
    const deliveryData = await deliveryRes.json();

    if (!pickupRes.ok || !deliveryRes.ok) {
      showAlert('Could not resolve full delivery route.', 'danger');
      return;
    }

    const highlightNodes = new Set([...(pickupData.path || []), ...(deliveryData.path || [])]);
    highlightedMapState = {
      pickupEdges: pathToEdgeSet(pickupData.path),
      deliveryEdges: pathToEdgeSet(deliveryData.path),
      highlightNodes
    };

    const info = document.getElementById('map-route-info');
    if (info) {
      info.innerHTML = `
        <strong>Delivery ${delivery.deliveryID} Route:</strong>
        <span style="color:#b45309;">Pickup (${volunteer.volunteerID} at ${volunteer.currentLocation} → ${donor.donorID} at ${donor.locationId}):</span> ${(pickupData.path || []).join(' → ')} (${pickupData.distance} km, ${pickupData.travelMinutes}m)
        &nbsp;|&nbsp;
        <span style="color:#15803d;">Drop-off (${donor.locationId} → ${receiver.receiverID} at ${receiver.locationId}):</span> ${(deliveryData.path || []).join(' → ')} (${deliveryData.distance} km, ${deliveryData.travelMinutes}m)
      `;
      info.classList.remove('hidden');
    }

    // Switch to Map tab
    const mapTabBtn = document.querySelector('.tab-btn[data-tab="tab-map"]');
    if (mapTabBtn) mapTabBtn.click();

    renderMap();
  } catch (err) {
    showAlert(`Error highlighting delivery route: ${err.message}`, 'danger');
  }
}

function renderMap() {
  const svg = document.getElementById('network-map-svg');
  if (!svg) return;

  const edges = graphData?.edges || [];
  const nodes = graphData?.nodes || Object.keys(NODE_COORDS);

  // Group entities by location
  const donorsAt = {};
  const receiversAt = {};
  const volunteersAt = {};

  (appState?.donors || []).forEach(d => {
    donorsAt[d.locationId] = donorsAt[d.locationId] || [];
    donorsAt[d.locationId].push(d.donorID);
  });
  (appState?.receivers || []).forEach(r => {
    receiversAt[r.locationId] = receiversAt[r.locationId] || [];
    receiversAt[r.locationId].push(r.receiverID);
  });
  (appState?.volunteers || []).forEach(v => {
    volunteersAt[v.currentLocation] = volunteersAt[v.currentLocation] || [];
    volunteersAt[v.currentLocation].push(v.volunteerID);
  });

  let svgContent = '';

  // 1. Draw edges with distance labels
  edges.forEach(e => {
    const p1 = NODE_COORDS[e.from];
    const p2 = NODE_COORDS[e.to];
    if (!p1 || !p2) return;

    const key = edgeKey(e.from, e.to);
    const isDelivery = highlightedMapState.deliveryEdges.has(key);
    const isPickup = highlightedMapState.pickupEdges.has(key);

    let stroke = '#cbd5e1';
    let strokeWidth = 3;
    if (isDelivery) {
      stroke = '#16a34a';
      strokeWidth = 6;
    } else if (isPickup) {
      stroke = '#d97706';
      strokeWidth = 6;
    }

    const mx = (p1.x + p2.x) / 2;
    const my = (p1.y + p2.y) / 2;

    svgContent += `<line x1="${p1.x}" y1="${p1.y}" x2="${p2.x}" y2="${p2.y}" stroke="${stroke}" stroke-width="${strokeWidth}" stroke-linecap="round" />`;
    svgContent += `<circle cx="${mx}" cy="${my}" r="11" fill="#ffffff" stroke="#cbd5e1" stroke-width="1" />`;
    svgContent += `<text x="${mx}" y="${my + 4}" text-anchor="middle" font-size="11" font-weight="700" fill="#334155">${e.distance}</text>`;
  });

  // 2. Draw nodes & entity markers
  nodes.forEach(nodeId => {
    const p = NODE_COORDS[nodeId];
    if (!p) return;

    const isHighlighted = highlightedMapState.highlightNodes.has(nodeId);
    const dList = donorsAt[nodeId] || [];
    const rList = receiversAt[nodeId] || [];
    const vList = volunteersAt[nodeId] || [];

    svgContent += `<circle cx="${p.x}" cy="${p.y}" r="22" fill="${isHighlighted ? '#eff6ff' : '#ffffff'}" stroke="${isHighlighted ? '#2563eb' : '#475569'}" stroke-width="${isHighlighted ? 3.5 : 2}" />`;
    svgContent += `<text x="${p.x}" y="${p.y + 4}" text-anchor="middle" font-size="12" font-weight="700" fill="#0f172a">${nodeId}</text>`;

    // Entity marker badges around node
    if (dList.length > 0) {
      svgContent += `<circle cx="${p.x - 20}" cy="${p.y - 20}" r="9" fill="#2563eb" /><text x="${p.x - 20}" y="${p.y - 16}" text-anchor="middle" font-size="9" font-weight="700" fill="#ffffff">D${dList.length}</text>`;
      svgContent += `<title>Donors at ${nodeId}: ${dList.join(', ')}</title>`;
    }
    if (rList.length > 0) {
      svgContent += `<circle cx="${p.x + 20}" cy="${p.y - 20}" r="9" fill="#16a34a" /><text x="${p.x + 20}" y="${p.y - 16}" text-anchor="middle" font-size="9" font-weight="700" fill="#ffffff">R${rList.length}</text>`;
    }
    if (vList.length > 0) {
      svgContent += `<circle cx="${p.x}" cy="${p.y + 28}" r="9" fill="#d97706" /><text x="${p.x}" y="${p.y + 32}" text-anchor="middle" font-size="9" font-weight="700" fill="#ffffff">V${vList.length}</text>`;
    }

    // Compact label under node listing IDs present
    const tags = [...dList, ...rList, ...vList];
    if (tags.length > 0) {
      svgContent += `<text x="${p.x}" y="${p.y + 48}" text-anchor="middle" font-size="10" fill="#475569">${tags.join(', ')}</text>`;
    }
  });

  svg.innerHTML = svgContent;
}

// ===================================================================
// Stage 7: Waiting Queue Dashboard
// ===================================================================

function renderWaitingQueueDashboard(state) {
  const toggleEl = document.getElementById('toggle-automatch');
  if (toggleEl && state && state.settings) {
    toggleEl.checked = Boolean(state.settings.autoMatch);
  }

  const listEl = document.getElementById('dashboard-waiting-queue');
  const badgeEl = document.getElementById('waiting-queue-count-badge');
  if (!listEl) return;

  const queue = (state && state.waitingQueue) ? state.waitingQueue : [];
  const activeCount = queue.filter(q => !q.isStale).length;
  if (badgeEl) {
    badgeEl.textContent = queue.length === activeCount
      ? `${activeCount} waiting`
      : `${activeCount} waiting (${queue.length - activeCount} pending cleanup)`;
  }

  if (queue.length === 0) {
    listEl.innerHTML = '<div class="empty-state">Waiting queue is empty.</div>';
    return;
  }

  listEl.innerHTML = queue.map(item => {
    const staleBadge = item.isStale
      ? `<span class="badge badge-danger">${escapeHtml(item.status)} (pending pass cleanup)</span>`
      : `<span class="badge badge-warning">${escapeHtml(item.status)}</span>`;
    return `
      <div class="waiting-queue-item ${item.isStale ? 'is-stale' : ''}">
        <div>
          <strong>#${item.position} &bull; ${escapeHtml(item.donationID)}</strong>
          <span>(${escapeHtml(formatFoodType(item.foodType))}, ${Number(item.remainingQty).toFixed(1)} kg left)</span>
        </div>
        <div style="display: flex; align-items: center; gap: 0.5rem;">
          <span class="text-muted" style="font-size: 0.82rem;">Expires: ${escapeHtml(item.expiryFormatted)}</span>
          ${staleBadge}
        </div>
      </div>
    `;
  }).join('');
}
