function setupNavigation() {
    const role = localStorage.getItem("userRole");
    const navigation = document.getElementById("navigation");

    if (!navigation) return;

    const commonLinks = `
        <a href="dashboard.html">Dashboard</a>
        <a href="books.html">Books</a>
        <a href="notifications.html">Notifications</a>
    `;

    const roleLinks = {
        admin: `
            <a href="sales.html">Sales</a>
            <a href="reports.html">Reports</a>
            <a href="users.html">User Management</a>
            <a href="settings.html">Settings</a>
            <a href="activity.html">Activity</a>
            <a href="trash.html">Trash</a>
        `,
        cashier: `
            <a href="sales.html">Sales</a>
            <a href="reports.html">Reports</a>
        `,
        storekeeper: `
            <a href="reports.html">Reports</a>
            <a href="trash.html">Trash</a>
        `
    };

    navigation.innerHTML = commonLinks + (roleLinks[role] || "");

    const currentPage = window.location.pathname.split("/").pop();

    navigation.querySelectorAll("a").forEach(link => {
        if (link.getAttribute("href") === currentPage) {
            link.classList.add("active");
            link.setAttribute("aria-current", "page");
        }
    });

    let logoutButton = document.getElementById("logoutButton");

    if (!logoutButton) {
        logoutButton = document.createElement("button");
        logoutButton.id = "logoutButton";
        logoutButton.className = "btn";
        logoutButton.textContent = "Logout";

        navigation.closest(".sidebar").appendChild(logoutButton);
    }

    logoutButton.addEventListener("click", () => {
        [
            "sessionToken",
            "userRole",
            "username",
            "fullName",
            "userId",
            "mustChangePassword"
        ].forEach(key => localStorage.removeItem(key));

        window.location.href = "index.html";
    });
}