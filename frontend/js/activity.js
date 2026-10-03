const sessionToken =
    localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

setupNavigation();

const activityMessage =
    document.getElementById("activityMessage");

const activityTableBody =
    document.getElementById("activityTableBody");

async function loadActivityLogs() {

    activityMessage.textContent =
        "Loading activity logs...";

    try {

        const response = await fetch(
            "http://localhost:18080/activity-logs",
            {
                method: "GET",
                headers: {
                    "Authorization":
                        `Bearer ${sessionToken}`
                }
            }
        );

        const data =
            await response.json();

        if (!response.ok) {

            activityMessage.textContent =
                "Failed to load activity logs.";

            return;
        }

        displayActivityLogs(data);

    } catch (error) {

        console.error(
            "Failed to load activity logs:",
            error
        );

        activityMessage.textContent =
            "Unable to connect to the server.";
    }
}

// Date formatter
function formatDateTime(dateTime) {

    const date =
        new Date(dateTime.replace(" ", "T"));

    return `
        ${date.toLocaleDateString("en-GB", {
            day: "2-digit",
            month: "short",
            year: "numeric"
        })}
        <br>
        ${date.toLocaleTimeString("en-US", {
            hour: "numeric",
            minute: "2-digit",
            hour12: true
        })}
    `;
}

function displayActivityLogs(activityList) {

    activityTableBody.innerHTML = "";

    activityList.forEach(function (activity) {

        let book = "-";
        let activityName = "";
        let details = "";

        if (activity.activity_type === "BOOK_ADDED") {

            activityName = "Added to inventory";

            const match =
                activity.description.match(
                    /Added book "(.*?)" to inventory\./
                );

            if (match) {
                book = match[1];
            }

        } else if (activity.activity_type === "BOOK_TRASHED") {

            activityName = "Moved to trash";

            const match =
                activity.description.match(
                    /Moved book "(.*?)" to Trash\./
                );

            if (match) {
                book = match[1];
            }

        } else if (activity.activity_type === "BOOK_RESTORED") {

            activityName = "Restored from Trash";

            const match =
                activity.description.match(
                    /Restored book "(.*?)" from Trash\./
                );

            if (match) {
                book = match[1];
            }

        } else if (activity.activity_type === "BOOK_PERMANENTLY_DELETED") {

            activityName = "Deleted";

            const match =
                activity.description.match(
                    /Permanently deleted book "(.*?)"\./
                );

            if (match) {
                book = match[1];
            }

        } else if (activity.activity_type === "BOOK_UPDATED") {

            activityName = "Updated";

            const match =
                activity.description.match(
                    /Updated book "(.*?)": (.*)\./
                );

            if (match) {

            book = match[1];

            const changes =
                match[2].split(", ");

            details = changes.map(function (change) {

                const parts =
                    change.split(": ");

                const field =
                    parts[0];

                const values =
                    parts[1].split(" - ");

                const oldValue =
                    values[0];

                const newValue =
                    values[1];

                if (field === "price") {

                    return `Price: ₦${Number(oldValue).toLocaleString()} → ₦${Number(newValue).toLocaleString()}`;
                }

                if (field === "quantity") {

                    return `Quantity: ${oldValue} → ${newValue}`;
                }

                if (field === "minimum stock") {

                    return `Minimum stock: ${oldValue} → ${newValue}`;
                }

                if (field === "title") {

                    return `Title: ${oldValue} → ${newValue}`;
                }

                if (field === "author") {

                    return `Author: ${oldValue} → ${newValue}`;
                }

                if (field === "ISBN") {

                    return `ISBN: ${oldValue} → ${newValue}`;
                }

                if (field === "category") {

                    return `Category: ${oldValue} → ${newValue}`;
                }

                return `${field}: ${oldValue} → ${newValue}`;

                }).join("<br>");
            }
        }

        const row =
            document.createElement("tr");

        row.innerHTML = `
            <td>${activity.username}</td>

            <td>${book}</td>

            <td>
                <strong>${activityName}</strong>

                ${
                    details
                    ? `<div>${details}</div>`
                    : ""
                }
            </td>

            <td>${formatDateTime(activity.created_at)}</td>
        `;

        activityTableBody.appendChild(row);
    });

    activityMessage.textContent =
        `${activityList.length} activity record(s) found.`;
}
loadActivityLogs();