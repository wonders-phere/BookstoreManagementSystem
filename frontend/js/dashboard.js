const sessionToken = localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

const fullName = localStorage.getItem("fullName");
const role = localStorage.getItem("userRole");

document.getElementById("welcomeMessage").textContent =
    `Welcome, ${fullName}`;

document.getElementById("userRole").textContent =
    `Role: ${role}`;


setupNavigation();

document.getElementById("logoutButton").addEventListener("click", function () {
    localStorage.clear();
    window.location.href = "index.html";
});

// Dashboard data logic
async function loadDashboardData() {

    const headers = {
        "Authorization": `Bearer ${sessionToken}`
    };

    try {

        const booksResponse = await fetch(
            "http://localhost:18080/books",
            {
                method: "GET",
                headers: headers
            }
        );

        const books = await booksResponse.json();

        document.getElementById("totalBooks").textContent =
            books.length;


        const stockResponse = await fetch(
            "http://localhost:18080/stock-check",
            {
                method: "GET",
                headers: headers
            }
        );

        if (!stockResponse.ok) {
            throw new Error("Failed to fetch low-stock count");
        }

        const lowStockData = await stockResponse.json();

        document.getElementById("lowStock").textContent =
            lowStockData.low_stock_count;


        const outOfStockBooks = books.filter(
            book => book.quantity === 0
        );

        document.getElementById("outOfStock").textContent =
            outOfStockBooks.length;


        const notificationsResponse = await fetch(
            "http://localhost:18080/notifications",
            {
                method: "GET",
                headers: headers
            }
        );

        const notifications = await notificationsResponse.json();

        document.getElementById("notificationCount").textContent =
            notifications.length;

    } catch (error) {

        console.error(
            "Failed to load dashboard data:",
            error
        );

    }
}


loadDashboardData();