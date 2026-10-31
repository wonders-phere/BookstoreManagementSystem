const API_URL = "http://localhost:18080";

const sessionToken = localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
} else {
    const fullName = localStorage.getItem("fullName");
    const role = localStorage.getItem("userRole");

    document.getElementById("welcomeMessage").textContent =
        `Welcome, ${fullName || "User"}`;

    document.getElementById("userRole").textContent =
        `Role: ${role || "Unknown"}`;

    setupNavigation();

    loadDashboardData();
}


// Dashboard data logic
async function loadDashboardData() {
    const headers = {
        Authorization: `Bearer ${sessionToken}`
    };

    try {
        const [booksResponse, stockResponse, notificationsResponse] =
            await Promise.all([
                fetch(`${API_URL}/books`, { headers }),
                fetch(`${API_URL}/stock-check`, { headers }),
                fetch(`${API_URL}/notifications`, { headers })
            ]);

        if (!booksResponse.ok ||
            !stockResponse.ok ||
            !notificationsResponse.ok) {
            throw new Error("Unable to retrieve dashboard information.");
        }

        const [books, stockData, notifications] = await Promise.all([
            booksResponse.json(),
            stockResponse.json(),
            notificationsResponse.json()
        ]);

        console.log(notifications);

        document.getElementById("totalBooks").textContent =
            books.length;

        document.getElementById("lowStock").textContent =
            stockData.low_stock_count;

        const outOfStockCount = books.filter(
            book => book.quantity === 0
        ).length;

        document.getElementById("outOfStock").textContent =
            outOfStockCount;

        const unreadCount = notifications.filter(
            notification => notification.is_read === 0
        ).length;

        document.getElementById("notificationCount").textContent =
            unreadCount;

    } catch (error) {
        console.error("Failed to load dashboard data:", error);
    }
}