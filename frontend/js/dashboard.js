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


const navigation = document.getElementById("navigation");

const commonLinks = `
    <a href="#">Dashboard</a>
    <a href="#">Books</a>
    <a href="#">Notifications</a>
`;

if (role === "admin") {

    navigation.innerHTML = commonLinks + `
        <a href="#">Sales</a>
        <a href="#">Reports</a>
        <a href="#">User Management</a>
        <a href="#">Settings</a>
    `;

} else if (role === "cashier") {

    navigation.innerHTML = commonLinks + `
        <a href="#">Sales</a>
    `;

} else if (role === "storekeeper") {

    navigation.innerHTML = commonLinks + `
        <a href="#">Reports</a>
    `;
}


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

        const lowStockBooks = await stockResponse.json();

        document.getElementById("lowStock").textContent =
            lowStockBooks.length;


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