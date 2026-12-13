const SUPABASE_URL = "https://ajqcinbqcrsgcxfgsmds.supabase.co";
const SUPABASE_ANON_KEY = "sb_publishable_N0LqoWzed-JPuEcpBgiEUw_xVgur3vI";

self.addEventListener("install", () => self.skipWaiting());
self.addEventListener("activate", (e) => e.waitUntil(self.clients.claim()));

function calculateDaysLeft(dueDateStr) {
  const today = new Date();
  today.setHours(0, 0, 0, 0);
  const [y, m, d] = dueDateStr.split("-").map(Number);
  const due = new Date(y, m - 1, d);
  due.setHours(0, 0, 0, 0);
  return Math.round((due - today) / (1000 * 60 * 60 * 24));
}

async function checkBillsInBackground() {
  const res = await fetch(`${SUPABASE_URL}/rest/v1/bills?select=*`, {
    headers: { apikey: SUPABASE_ANON_KEY }
  });
  const bills = await res.json();

  for (const bill of bills) {
    const daysLeft = calculateDaysLeft(bill.due_date);
    if (daysLeft === 0) {
      await self.registration.showNotification("Autopay: DUE TODAY (Red Alert)", {
        body: `${bill.bill_name} (${bill.bill_code}) of ₹${bill.amount} is due today!`,
        tag: `bill-${bill.id}`
      });
    } else if (daysLeft >= 1 && daysLeft <= 5) {
      await self.registration.showNotification("Autopay: DUE SOON (Yellow Alert)", {
        body: `${bill.bill_name} (${bill.bill_code}) of ₹${bill.amount} is due in ${daysLeft} day(s).`,
        tag: `bill-${bill.id}`
      });
    }
  }
}

// Runs automatically in the background when the browser wakes the Service Worker
self.addEventListener("periodicsync", (event) => {
  if (event.tag === "check-autopay-bills") {
    event.waitUntil(checkBillsInBackground());
  }
});

// Opens the dashboard when the user clicks the notification
self.addEventListener("notificationclick", (event) => {
  event.notification.close();
  event.waitUntil(clients.openWindow("./"));
});