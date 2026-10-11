const sessionToken =
    localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

const staffFilter =
    document.getElementById("staffFilter");

const activityFilter = document.getElementById("activityFilter");

const startDate = document.getElementById("startDate");

const endDate = document.getElementById("endDate");

const clearFilters = document.getElementById("clearFilters");

let activityData = [];

setupNavigation();

const activityMessage = document.getElementById("activityMessage");

const activityTableBody = document.getElementById("activityTableBody");

async function loadActivityLogs() {

    activityMessage.textContent = "Loading activity logs...";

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

        const data = await response.json();

        if (!response.ok) {
            activityMessage.textContent = "Failed to load activity logs.";
            return;
        }

        activityData = data;

        populateStaffFilter(data);
        populateActivityFilter();
        displayActivityLogs(data);

    } catch (error) {

        console.error(
            "Failed to load activity logs:",
            error
        );

        activityMessage.textContent = "Unable to connect to the server.";
    }
}

// Date formatter
function formatDateTime(dateTime) {

    const date = new Date(dateTime.replace(" ", "T"));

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

function populateStaffFilter(activityList) {

    const usernames = [];

    activityList.forEach(function (activity) {

        if (!usernames.includes(activity.username)) {
            usernames.push(activity.username);
        }

    });

    staffFilter.innerHTML = `<option value="">All</option>`;

    usernames.forEach(function (username) {

        staffFilter.innerHTML += `<option value="${username}">${username}</option>`;
    });
}

function populateActivityFilter() {

    const activities = [
        {
            value: "BOOK_ADDED",
            label: "Added to inventory"
        },
        {
            value: "BOOK_UPDATED",
            label: "Updated"
        },
        {
            value: "BOOK_RESTOCKED",
            label: "Restocked"
        },
        {
            value: "BOOK_SOLD",
            label: "Sold"
        },
        {
            value: "BOOK_TRASHED",
            label: "Moved to trash"
        },
        {
            value: "BOOK_RESTORED",
            label: "Restored from Trash"
        },
        {
            value: "BOOK_DELETED",
            label: "Deleted"
        }
    ];

    activityFilter.innerHTML = `<option value="">All Activities</option>`;

    activities.forEach(function (activity) {

        activityFilter.innerHTML +=
            `<option value="${activity.value}">
                ${activity.label}
            </option>`;

    });
}

function applyFilters(activityList) {

    const selectedStaff = staffFilter.value;

    const selectedActivity = activityFilter.value;

    const filteredActivities = activityList.filter(function (activity) {

            const matchesStaff = !selectedStaff || activity.username === selectedStaff;

            const matchesActivity = !selectedActivity || activity.activity_type === selectedActivity;

            return matchesStaff && matchesActivity;
        });

    displayActivityLogs(filteredActivities);
}

function applyFilters(activityList) {

    const selectedStaff = staffFilter.value;

    const selectedActivity = activityFilter.value;

    const selectedStartDate = startDate.value;

    const selectedEndDate = endDate.value;

    const filteredActivities = activityList.filter(function (activity) {

            const activityDate = activity.created_at.substring(0, 10);

            const matchesStaff = !selectedStaff || activity.username === selectedStaff;

            const matchesActivity = !selectedActivity || activity.activity_type === selectedActivity;

            const matchesStartDate = !selectedStartDate || activityDate >= selectedStartDate;

            const matchesEndDate = !selectedEndDate || activityDate <= selectedEndDate;

            return (
                matchesStaff &&
                matchesActivity &&
                matchesStartDate &&
                matchesEndDate
            );
        });

    displayActivityLogs(filteredActivities);
}

clearFilters.addEventListener("click", function () {

    staffFilter.value = "";
    activityFilter.value = "";
    startDate.value = "";
    endDate.value = "";

    applyFilters(activityData);
});


function displayActivityLogs(activityList) {

    activityTableBody.innerHTML = "";

    // Group the books belonging to the same sale.
    const groupedActivities = [];
    const salesByTransaction = new Map();

    activityList.forEach(function (activity) {

        if (activity.activity_type === "SALE_COMPLETED") {

            const transactionId = activity.transaction_id;

            if (!salesByTransaction.has(transactionId)) {

                const groupedSale = {
                    ...activity,
                    books: []
                };

                salesByTransaction.set(
                    transactionId,
                    groupedSale
                );

                groupedActivities.push(groupedSale);
            }

            const sale = salesByTransaction.get(transactionId);

            // Avoid adding the same book twice if the API returns duplicates.
            const bookTitle = activity.sale_book_title || "Unknown book";
            const quantity = Number(activity.sale_quantity) || 0;

            const existingBook = sale.books.find(function (book) {
                return book.title === bookTitle;
            });

            if (existingBook) {
                existingBook.quantity = Math.max(
                    existingBook.quantity,
                    quantity
                );
            } else {
                sale.books.push({
                    title: bookTitle,
                    quantity: quantity
                });
            }

        } else {

            groupedActivities.push(activity);
        }
    });

    groupedActivities.forEach(function (activity) {

        const book = activity.book_title || "-";
        let activityName = "";
        let details = "";

        if (activity.activity_type === "SALE_COMPLETED") {

            activityName = "Sold";

            const bookTitles = activity.books.map(function (book) {
                return `<div class="sale-book-item">${book.title}</div>`;
            }).join("");

            details = activity.books.map(function (book) {
                const copyLabel = book.quantity === 1 ? "copy" : "copies";

                return `
                    <div class="sale-book-item">
                        ${book.quantity} ${copyLabel}
                    </div>
                `;
            }).join("");

            activity.saleBookTitles = bookTitles;

        } else if (activity.activity_type === "BOOK_ADDED") {

            activityName = "Added to inventory";

        } else if (activity.activity_type === "BOOK_SOLD") {

            activityName = "Sold";
            details = activity.description;

        } else if (activity.activity_type === "BOOK_TRASHED") {

            activityName = "Moved to trash";

        } else if (activity.activity_type === "BOOK_RESTORED") {

            activityName = "Restored from Trash";

        } else if (activity.activity_type === "BOOK_DELETED") {

            activityName = "Deleted";

        } else if (activity.activity_type === "BOOK_RESTOCKED") {

            activityName = "Restocked";

            const match = activity.description.match(
                /added (\d+) copies to inventory/
            );

            if (match) {
                details = `${match[1]} copies added`;
            }

        } else if (activity.activity_type === "BOOK_UPDATED") {

            activityName = "Updated";

            const match = activity.description.match(
                /Updated book ".*?": (.*)\./
            );

            if (match) {

                const changes = match[1].split(", ");

                details = changes.map(function (change) {

                    const parts = change.split(": ");
                    const field = parts[0];
                    const values = parts[1].split(" -> ");
                    const oldValue = values[0];
                    const newValue = values[1];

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

        const row = document.createElement("tr");

        row.innerHTML = `<td>${activity.username}</td>

        <td>
            ${
                activity.activity_type === "SALE_COMPLETED"
                    ? activity.saleBookTitles
                    : book
            }
        </td>

        <td>
            <strong>${activityName}</strong>
            ${details ? `<div>${details}</div>` : ""}
        </td>

        <td>${formatDateTime(activity.created_at)}</td>
    `;

    activityTableBody.appendChild(row);
    });

    activityMessage.textContent =
        `${groupedActivities.length} activity record(s) found.`;
}

loadActivityLogs();

// Time filter event listeners
staffFilter.addEventListener("change", function () {
    applyFilters(activityData);
});

activityFilter.addEventListener("change", function () {
    applyFilters(activityData);
});