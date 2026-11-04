const API_URL = "http://localhost:18080";

const sessionToken = localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

const staffFilter = document.getElementById("staffFilter");
const activityFilter = document.getElementById("activityFilter");
const startDate = document.getElementById("startDate");
const endDate = document.getElementById("endDate");
const clearFilters = document.getElementById("clearFilters");

const activityMessage = document.getElementById("activityMessage");
const activityTableBody = document.getElementById("activityTableBody");

let activityData = [];
let usersData = [];

setupNavigation();

// Activity types and their display labels
const activityTypes = [
    { value: "BOOK_ADDED", label: "Added to inventory" },
    { value: "BOOK_UPDATED", label: "Updated" },
    { value: "BOOK_RESTOCKED", label: "Restocked" },
    { value: "SALE_COMPLETED", label: "Sold" },
    { value: "BOOK_TRASHED", label: "Moved to trash" },
    { value: "BOOK_RESTORED", label: "Restored from Trash" },
    { value: "BOOK_DELETED", label: "Deleted" },

    { value: "user_creation", label: 'User Creation'},
    { value: "user_update", label: "User Updated"},
    { value: "password_reset", label: "Password Reset" },
    { value: "user_deactivation", label: "User Deactivated" },
    { value: "user_activation", label: "User Activated" },

    { value: "user_login", label: "Login" },
    { value: "user_logout", label: "Logout" },
    { value: "password_change", label: "Password Changed" },
];

// Load all users
async function loadUsersForFilter() {
    try {
        const response = await fetch(`${API_URL}/users`, {
            method: "GET",
            headers: {
                Authorization: `Bearer ${sessionToken}`
            }
        });

        const data = await response.json();

        if (!response.ok) {
            throw new Error(data.message || "Failed to load users.");
        }

        usersData = Array.isArray(data) ? data : data.users || [];

        populateStaffFilter();

    } catch (error) {
        console.error("Failed to load users for activity filter:", error);
    }
}

// Load activity logs
async function loadActivityLogs() {
    activityMessage.textContent = "Loading activity logs...";

    try {
        const response = await fetch(`${API_URL}/activity-logs`, {
            method: "GET",
            headers: {
                Authorization: `Bearer ${sessionToken}`
            }
        });

        const data = await response.json();

        if (!response.ok) {
            throw new Error(
                data.message || data.error || "Failed to load activity logs."
            );
        }

        activityData = Array.isArray(data) ? data : [];

        populateStaffFilter();
        populateActivityFilter();
        applyFilters();

    } catch (error) {
        console.error("Failed to load activity logs:", error);
        activityMessage.textContent = error.message || "Unable to connect to the server.";
    }
}

// Populate staff filter
function populateStaffFilter() {
    const usernames = [
        ...new Set(
            usersData
                .filter(user =>
                    user.is_active === true ||
                    user.is_active === 1 ||
                    user.is_active === "1"
                )
                .map(user => user.username)
                .filter(Boolean)
        )
    ].sort((a, b) => a.localeCompare(b));

    staffFilter.replaceChildren(new Option("All", ""));

    usernames.forEach(username => {
        staffFilter.add(new Option(username, username));
    });
}

// Populate activity filter
function populateActivityFilter() {
    activityFilter.replaceChildren(
        new Option("All Activities", "")
    );

    activityTypes.forEach(activity => {
        activityFilter.add(
            new Option(activity.label, activity.value)
        );
    });
}

// Apply all filters
function applyFilters() {
    const selectedStaff = staffFilter.value;
    const selectedActivity = activityFilter.value;
    const selectedStartDate = startDate.value;
    const selectedEndDate = endDate.value;

    const filteredActivities = activityData.filter(activity => {
        const activityDate = activity.created_at
            ? activity.created_at.substring(0, 10)
            : "";

        const matchesStaff =
            !selectedStaff || activity.username === selectedStaff;

        const matchesActivity =
            !selectedActivity ||
            activity.activity_type === selectedActivity;

        const matchesStartDate =
            !selectedStartDate || activityDate >= selectedStartDate;

        const matchesEndDate =
            !selectedEndDate || activityDate <= selectedEndDate;

        return (
            matchesStaff &&
            matchesActivity &&
            matchesStartDate &&
            matchesEndDate
        );
    });

    displayActivityLogs(filteredActivities);
}

// Format date and time
function formatDateTime(dateTime) {
    if (!dateTime) return null;

    const date = new Date(dateTime.replace(" ", "T"));

    if (Number.isNaN(date.getTime())) {
        return null;
    }

    return {
        date: date.toLocaleDateString("en-GB", {
            day: "2-digit",
            month: "short",
            year: "numeric"
        }),

        time: date.toLocaleTimeString("en-US", {
            hour: "numeric",
            minute: "2-digit",
            hour12: true
        })
    };
}

// Group books belonging to the same sale
function groupSaleActivities(activities) {
    const groupedActivities = [];
    const salesByTransaction = new Map();

    activities.forEach(activity => {
        if (activity.activity_type !== "SALE_COMPLETED") {
            groupedActivities.push(activity);
            return;
        }

        const transactionId = activity.transaction_id;

        // Keep sales without a transaction ID separate.
        const key = transactionId ?? Symbol();

        if (!salesByTransaction.has(key)) {
            const groupedSale = {
                ...activity,
                books: []
            };

            salesByTransaction.set(key, groupedSale);
            groupedActivities.push(groupedSale);
        }

        const sale = salesByTransaction.get(key);

        const bookTitle = activity.sale_book_title || "Unknown book";
        const quantity = Number(activity.sale_quantity) || 0;

        const existingBook = sale.books.find(
            book => book.title === bookTitle
        );

        if (existingBook) {
            existingBook.quantity = Math.max(
                existingBook.quantity,
                quantity
            );
        } else {
            sale.books.push({
                title: bookTitle,
                quantity
            });
        }
    });

    return groupedActivities;
}

// Create a table cell
function createCell(content) {
    const cell = document.createElement("td");

    if (content instanceof Node) {
        cell.appendChild(content);
    } else {
        cell.textContent = content ?? "—";
    }

    return cell;
}

// Display date and time in separate lines
function createDateTimeCell(dateTime) {
    const formatted = formatDateTime(dateTime);

    if (!formatted) {
        return createCell("—");
    }

    const content = document.createElement("div");

    const date = document.createElement("div");
    date.textContent = formatted.date;

    const time = document.createElement("div");
    time.textContent = formatted.time;

    content.append(date, time);

    return createCell(content);
}

// Get activity label
function getActivityLabel(activityType) {
    const activity = activityTypes.find(
        item => item.value === activityType
    );

    return activity ? activity.label : activityType || "Unknown activity";
}

// Format book update details
function formatUpdateDetails(description) {
    if (!description) return [];

    const match = description.match(/Updated book ".*?": (.*)\./);

    if (!match) return [description];

    const changes = match[1].split(", ");

    return changes.map(change => {
        const parts = change.split(": ");

        if (parts.length < 2) return change;

        const field = parts[0];
        const values = parts[1].split(" -> ");

        if (values.length < 2) return change;

        const [oldValue, newValue] = values;

        switch (field) {
            case "price":
                return `Price: ₦${Number(oldValue).toLocaleString()} → ₦${Number(newValue).toLocaleString()}`;

            case "quantity":
                return `Quantity: ${oldValue} → ${newValue}`;

            case "minimum stock":
                return `Minimum stock: ${oldValue} → ${newValue}`;

            case "title":
                return `Title: ${oldValue} → ${newValue}`;

            case "author":
                return `Author: ${oldValue} → ${newValue}`;

            case "ISBN":
                return `ISBN: ${oldValue} → ${newValue}`;

            case "category":
                return `Category: ${oldValue} → ${newValue}`;

            default:
                return `${field}: ${oldValue} → ${newValue}`;
        }
    });
}

// Create activity details
function createActivityDetails(activity) {
    const details = document.createElement("div");

    switch (activity.activity_type) {
        case "SALE_COMPLETED":
            activity.books.forEach(book => {
                const item = document.createElement("div");
                const copyLabel = book.quantity === 1 ? "copy" : "copies";

                item.textContent = `${book.quantity} ${copyLabel}`;
                item.classList.add("sale-book-item");

                details.appendChild(item);
            });
            break;

        case "BOOK_RESTOCKED": {
            const match = activity.description?.match(
                /added (\d+) copies to inventory/
            );

            if (match) {
                details.textContent = `${match[1]} copies added`;
            }
            break;
        }

        case "BOOK_UPDATED":
            formatUpdateDetails(activity.description).forEach(change => {
                const item = document.createElement("div");
                item.textContent = change;
                details.appendChild(item);
            });
            break;

        case "user_creation":
            details.textContent = activity.description || "";
            break;

        case "user_update":
            details.textContent = activity.description || "";
            details.style.whiteSpace = "pre-line";
            break;

        case "password_reset":
            details.textContent = activity.description || "";
            break;
        
        case "user_deactivation":
            details.textContent = activity.description || "";
            break;
        case "user_activation":
            details.textContent = activity.description || "";
            break;

        case "user_login":
            details.textContent = activity.description || "";
            break;

        case "password_change":
            details.textContent = activity.description || "";
            break;

        case "user_logout":
            details.textContent = activity.description || "";
            break;
    }

    return details;
}

// Display activity logs
function displayActivityLogs(activities) {
    activityTableBody.replaceChildren();

    const groupedActivities = groupSaleActivities(activities);

    groupedActivities.forEach(activity => {
        const row = document.createElement("tr");

        const usernameCell = createCell(activity.username);
        const bookCell = document.createElement("td");
        const activityCell = document.createElement("td");

        if (activity.activity_type === "SALE_COMPLETED") {
            activity.books.forEach(book => {
                const item = document.createElement("div");
                item.textContent = book.title;
                item.classList.add("sale-book-item");

                bookCell.appendChild(item);
            });
        } else {
            bookCell.textContent = activity.book_title || "—";
        }

        const activityLabel = document.createElement("strong");
        activityLabel.textContent = getActivityLabel(activity.activity_type);

        activityCell.appendChild(activityLabel);

        const details = createActivityDetails(activity);

        if (details.hasChildNodes() || details.textContent) {
            activityCell.appendChild(details);
        }

        row.append(
            usernameCell,
            bookCell,
            activityCell,
            createDateTimeCell(activity.created_at)
        );

        activityTableBody.appendChild(row);
    });

    activityMessage.textContent =
        `${groupedActivities.length} activity record(s) found.`;
}

// Clear all filters
clearFilters.addEventListener("click", () => {
    staffFilter.value = "";
    activityFilter.value = "";
    startDate.value = "";
    endDate.value = "";

    applyFilters();
});

// Filter event listeners
staffFilter.addEventListener("change", applyFilters);
activityFilter.addEventListener("change", applyFilters);
startDate.addEventListener("change", applyFilters);
endDate.addEventListener("change", applyFilters);

// Initial load
if (sessionToken) {
    loadActivityLogs();
    loadUsersForFilter();
}