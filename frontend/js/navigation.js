function setupNavigation() {

    const role = localStorage.getItem("userRole");
    const navigation = document.getElementById("navigation");

    if (!navigation) {
        return;
    }

    const commonLinks = `
        <a href="dashboard.html">Dashboard</a>
        <a href="books.html">Books</a>
        <a href="notifications.html">Notifications</a>
    `;

    if (role === "admin") {

        navigation.innerHTML = commonLinks + `
            <a href="sales.html">Sales</a>
            <a href="reports.html">Reports</a>
            <a href="users.html">User Management</a>
            <a href="settings.html">Settings</a>
            <a href="activity.html">Activity</a>
            <a href="trash.html">Trash</a>
        
        `;

    } else if (role === "cashier") {

        navigation.innerHTML = commonLinks + `
            <a href="sales.html">Sales</a>
            <a href="reports.html">Reports</a>
        `;

    } else if (role === "storekeeper") {

        navigation.innerHTML = commonLinks + `
            <a href="reports.html">Reports</a>
            <a href="trash.html">Trash</a>
        `;
    }
}