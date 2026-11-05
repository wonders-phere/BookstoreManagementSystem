function setupNavigation() {
    const role = localStorage.getItem("userRole");
    const navigation = document.getElementById("navigation");
    const sidebar = navigation.closest(".sidebar");

    if (!sidebar) return;

    sidebar.id = "sidebar";

    if (!navigation) return;

    const commonLinks = `
        <a href="dashboard.html">Dashboard</a>
        <a href="books.html">Books</a>
    `;

    const roleLinks = {
        admin: `
            <a href="transactions.html">Transactions</a>
            <a href="activity.html">Activity</a>
            <a href="notifications.html">Notifications</a>
            <a href="reports.html">Reports</a>
            <a href="users.html">User Management</a>
            <a href="trash.html">Trash</a>
            <a href="settings.html">Settings</a>
        `,
        cashier: `
            <a href="transactions.html">Transactions</a>
            <a href="notifications.html">Notifications</a>
            <a href="reports.html">Reports</a>
        `,
        storekeeper: `
            <a href="notifications.html">Notifications</a>
            <a href="reports.html">Reports</a>
            <a href="trash.html">Trash</a>
        `
    };

    // Create mobile menu button
    let menuButton = document.getElementById("menuButton");

    if (!menuButton) {
        menuButton = document.createElement("button");
        menuButton.id = "menuButton";
        menuButton.type = "button";
        menuButton.setAttribute("aria-label", "Open navigation menu");
        menuButton.setAttribute("aria-controls", "sidebar");
        menuButton.setAttribute("aria-expanded", "false");

        menuButton.innerHTML = `
            <svg viewBox="0 0 24 24" aria-hidden="true">
                <path d="M3 6h18"/>
                <path d="M3 12h18"/>
                <path d="M3 18h18"/>
            </svg>
        `;

        document.body.appendChild(menuButton);
    }

    // Create backdrop
    let menuBackdrop = document.getElementById("menuBackdrop");

    if (!menuBackdrop) {
        menuBackdrop = document.createElement("div");
        menuBackdrop.id = "menuBackdrop";
        document.body.appendChild(menuBackdrop);
    }

    // Open and close menu
    function closeMenu() {
        sidebar.classList.remove("sidebar-open");
        menuBackdrop.classList.remove("backdrop-visible");

        menuButton.setAttribute("aria-expanded", "false");
        menuButton.setAttribute("aria-label", "Open navigation menu");
    }

    menuButton.addEventListener("click", function () {
        const isOpen = sidebar.classList.toggle("sidebar-open");

        menuBackdrop.classList.toggle("backdrop-visible", isOpen);

        menuButton.setAttribute("aria-expanded", String(isOpen));
        menuButton.setAttribute(
            "aria-label",
            isOpen ? "Close navigation menu" : "Open navigation menu"
        );
    });

    menuBackdrop.addEventListener("click", closeMenu);

    navigation.addEventListener("click", function (event) {
        if (event.target.closest("a")) {
            closeMenu();
        }
    });

    document.addEventListener("keydown", function (event) {
        if (event.key === "Escape") {
            closeMenu();
        }
    });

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

    logoutButton.addEventListener("click", async () => {
        const token = localStorage.getItem("sessionToken");

        try {
            if (token) {
                await fetch("http://localhost:18080/logout", {
                    method: "POST",
                    headers: {
                        "Authorization": `Bearer ${token}`
                    }
                });
            }
        } catch (error) {
            console.error("Logout request failed:", error);
        } finally {
            [
                "sessionToken",
                "userRole",
                "username",
                "fullName",
                "userId",
                "mustChangePassword"
            ].forEach(key => localStorage.removeItem(key));

            window.location.href = "index.html";
        }
    });
}