const SUPABASE_URL = "https://ajqcinbqcrsgcxfgsmds.supabase.co";
const SUPABASE_ANON_KEY = "sb_publishable_N0LqoWzed-JPuEcpBgiEUw_xVgur3vI";
const API_BASE = `${SUPABASE_URL}/rest/v1/bills`;

const headers = {
  "apikey": SUPABASE_ANON_KEY,
  "Content-Type": "application/json",
  "Prefer": "return=representation"
};
// Calculate exact calendar days left: due_date - today_date
function calculateDaysLeft(dueDateStr) {
  const today = new Date();
  today.setHours(0, 0, 0, 0);
  const [y, m, d] = dueDateStr.split("-").map(Number);
  const due = new Date(y, m - 1, d);
  due.setHours(0, 0, 0, 0);
  return Math.round((due - today) / (1000 * 60 * 60 * 24));
}

function getAlertStatus(daysLeft) {
  if (daysLeft < 0) return { level: "overdue", label: `OVERDUE (${Math.abs(daysLeft)}d ago)` };
  if (daysLeft === 0) return { level: "red", label: "RED ALERT: DUE TODAY" };
  if (daysLeft >= 1 && daysLeft <= 5) return { level: "yellow", label: `YELLOW ALERT: DUE SOON (${daysLeft}d left)` };
  return { level: "green", label: `SAFE: DUE LATER (${daysLeft}d left)` };
}

async function loadBills() {
  const res = await fetch(`${API_BASE}?select=*&order=due_date.asc`, { headers });
  const bills = await res.json();
  renderBills(bills);
}

function renderBills(bills) {
  const grid = document.getElementById("billsGrid");
  grid.innerHTML = "";

  let red = 0, yellow = 0, green = 0;
  const urgentMessages = [];

  bills.forEach(bill => {
    const daysLeft = calculateDaysLeft(bill.due_date);
    const status = getAlertStatus(daysLeft);

    if (status.level === "red") {
      red++;
      urgentMessages.push(`🔴 ${bill.bill_name} (${bill.bill_code}) — ₹${bill.amount} is DUE TODAY!`);
    } else if (status.level === "yellow") {
      yellow++;
      urgentMessages.push(`🟡 ${bill.bill_name} (${bill.bill_code}) — ₹${bill.amount} is due in ${daysLeft} day(s).`);
    } else if (status.level === "green") {
      green++;
    }

    const card = document.createElement("div");
    card.className = `bill-card ${status.level}`;
    card.innerHTML = `
      <span class="badge ${status.level}">${status.label}</span>
      <div class="bill-title">${bill.bill_name}</div>
      <div class="bill-meta">ID: ${bill.bill_code} • Due: ${bill.due_date}</div>
      <div class="bill-amount">₹${Number(bill.amount).toFixed(2)}</div>
      <button class="delete-btn" onclick="deleteBill(${bill.id})">Mark Paid / Delete</button>
    `;
    grid.appendChild(card);
  });

  document.getElementById("redCount").textContent = red;
  document.getElementById("yellowCount").textContent = yellow;
  document.getElementById("greenCount").textContent = green;

  // Trigger in-app pop-up + browser notification if Red or Yellow alerts exist
  if (urgentMessages.length > 0 && !sessionStorage.getItem("alertShown")) {
    sessionStorage.setItem("alertShown", "true");
    showPopupModal(urgentMessages.join("\n"));
    triggerBrowserNotification(urgentMessages[0]);
  }
}

function showPopupModal(text) {
  document.getElementById("modalBody").innerText = text;
  document.getElementById("alertModal").classList.remove("hidden");
}

function triggerBrowserNotification(message) {
  if ("Notification" in window && Notification.permission === "granted") {
    new Notification("Autopay Reminder Alert", { body: message });
  }
}

document.getElementById("closeModalBtn").addEventListener("click", () => {
  document.getElementById("alertModal").classList.add("hidden");
});

document.getElementById("notifyBtn").addEventListener("click", async () => {
  if ("Notification" in window) {
    const perm = await Notification.requestPermission();
    alert(perm === "granted" ? "Browser notifications enabled!" : "Permission denied.");
  }
});

document.getElementById("billForm").addEventListener("submit", async (e) => {
  e.preventDefault();
  const payload = {
    bill_code: document.getElementById("billCode").value.trim(),
    bill_name: document.getElementById("billName").value.trim(),
    amount: parseFloat(document.getElementById("amount").value),
    due_date: document.getElementById("dueDate").value
  };

  await fetch(API_BASE, {
    method: "POST",
    headers,
    body: JSON.stringify(payload)
  });

  // Notify local C backend to immediately re-check Supabase and fire OS alert if needed
  fetch("http://localhost:8080/api/recheck").catch(() => {});

  e.target.reset();
  sessionStorage.removeItem("alertShown");
  loadBills();
});

async function deleteBill(id) {
  await fetch(`${API_BASE}?id=eq.${id}`, { method: "DELETE", headers });
  loadBills();
}

loadBills();
//extra
async function registerBackgroundWorker() {
  if (!("serviceWorker" in navigator)) return;

  const reg = await navigator.serviceWorker.register("sw.js");
  if ("periodicSync" in reg) {
    try {
      await reg.periodicSync.register("check-autopay-bills", {
        minInterval: 30 * 60 * 1000 // Request check every 30 minutes
      });
    } catch (err) {
      console.log("Periodic sync requires site engagement or PWA install:", err);
    }
  }
}

registerBackgroundWorker();