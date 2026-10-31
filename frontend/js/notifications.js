const sessionToken = localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

setupNavigation();

const notificationsList = document.getElementById("notifications-list");
const unreadCount = document.getElementById("unread-count");
const notificationsMessage = document.getElementById("notifications-message");

async function loadNotifications() {
    notificationsList.textContent = "Loading notifications...";

    try {
        const response = await fetch(
            `http://localhost:18080/notifications`,
            {
                method: "GET",
                headers: {
                    "Authorization": `Bearer ${sessionToken}`
                }
            }
        );

        if (!response.ok) {
            throw new Error("Failed to load notifications");
        }

        const notifications = await response.json();

        notificationsList.replaceChildren();

        const unread = notifications.filter(
            notification => Number(notification.is_read) === 0
        ).length;

        unreadCount.textContent = `${unread} unread`;

        if (notifications.length === 0) {
            notificationsList.textContent = "You have no notifications.";
            return;
        }

        
        notifications.forEach(notification => {
            const card = document.createElement("article");
            card.className = "notification-card";

            card.dataset.notificationId = notification.notification_id;

            const isReportNotification =
                notification.report_id !== undefined &&
                notification.report_id !== null;

            if (isReportNotification) {
                card.classList.add("report-notification");
                card.dataset.reportId = notification.report_id;

                card.tabIndex = 0;
                card.setAttribute("role", "link");
                card.setAttribute("aria-label", "Open daily sales report");
            }

            const isRead = Number(notification.is_read) === 1;

            if (!isRead) {
                card.classList.add("unread");
            }

            const details = document.createElement("div");
            details.className = "notification-details";

            const message = document.createElement("p");
            message.className = "notification-message";
            message.textContent = notification.message;

            const date = document.createElement("small");
            date.className = "notification-date";

            const createdAt = new Date(
                notification.created_at.replace(" ", "T")
            );

            date.textContent = Number.isNaN(createdAt.getTime())
                ? notification.created_at
                : createdAt.toLocaleString();

            details.append(message, date);
            card.appendChild(details);

            if (!isRead) {
                const button = document.createElement("button");
                button.type = "button";
                button.textContent = "Mark as read";

                card.appendChild(button);
            } else {
                const status = document.createElement("small");
                status.className = "notification-status";
                status.textContent = " ";
                card.appendChild(status);
            }

            notificationsList.appendChild(card);
        });

    } catch (error) {
        notificationsList.textContent = error.message;
    }
}

// Click handler
notificationsList.addEventListener("click", async function (event) {

    const button = event.target.closest("button");

    // Mark notification as read
    if (button) {
        event.stopPropagation();

        const card = button.closest(".notification-card");
        const notificationId = card.dataset.notificationId;

        button.disabled = true;
        notificationsMessage.textContent = "";

        try {
            const response = await fetch(
                `http://localhost:18080/notifications/${notificationId}/read`,
                {
                    method: "POST",
                    headers: {
                        "Authorization": `Bearer ${sessionToken}`
                    }
                }
            );

            if (!response.ok) {
                throw new Error("Failed to mark notification as read.");
            }

            await loadNotifications();

        } catch (error) {
            notificationsMessage.textContent = error.message;
            button.disabled = false;
        }

        return;
    }

    // Open daily sales report
    const card = event.target.closest(".report-notification");

    if (card && card.dataset.reportId) {
        window.location.href =
            `reports.html?report_id=${card.dataset.reportId}`;
    }
});

// Keyboard support
notificationsList.addEventListener("keydown", function (event) {

    if (
        event.key !== "Enter" &&
        event.key !== " "
    ) {
        return;
    }

    const card = event.target.closest(".report-notification");

    if (!card || event.target.closest("button")) {
        return;
    }

    event.preventDefault();

    window.location.href =
        `reports.html?report_id=${card.dataset.reportId}`;
});

loadNotifications();
