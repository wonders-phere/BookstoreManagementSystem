const sessionToken = localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

setupNavigation();

const notificationsList = document.getElementById("notifications-list");
const unreadCount = document.getElementById("unread-count");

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

            const isReportNotification =
                notification.report_id !== undefined &&
                notification.report_id !== null;

            if (isReportNotification) {
                card.classList.add("report-notification");
                card.tabIndex = 0;
                card.setAttribute("role", "link");
                card.setAttribute("aria-label", "Open daily sales report");

                const openReport = () => {
                    window.location.href =
                        `reports.html?report_id=${notification.report_id}`;
                };

                card.addEventListener("click", openReport);

                card.addEventListener("keydown", event => {
                    if (event.key === "Enter" || event.key === " ") {
                        event.preventDefault();
                        openReport();
                    }
                });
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

                button.addEventListener("click", async () => {
                    event.stopPropagation();
                    button.disabled = true;

                    try {
                        const response = await fetch(
                            `http://localhost:18080/notifications/${notification.notification_id}/read`,
                            {
                                method: "POST",
                                headers: {
                                    "Authorization": `Bearer ${sessionToken}`
                                }
                            }
                        );

                        if (!response.ok) {
                            throw new Error("Failed to mark notification as read");
                        }

                        await loadNotifications();
                    } catch (error) {
                        alert(error.message);
                        button.disabled = false;
                    }
                });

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

loadNotifications();
