const sessionToken = localStorage.getItem("sessionToken");
const role = localStorage.getItem("userRole");
const fullName = localStorage.getItem("fullName");

const API_BASE_URL = "http://localhost:18080";

// Authentication and role checks
if (!sessionToken) {
    window.location.href = "index.html";
}

if (
    role !== "admin" &&
    role !== "storekeeper" &&
    role !== "cashier"
) {
    window.location.href = "index.html";
}

const isAdmin = role === "admin";
const isStorekeeper = role === "storekeeper";
const isCashier = role === "cashier";

const reportsContainer = document.getElementById("reportsContainer");

// Role Visibility
if (isStorekeeper) {
    reportsContainer.querySelectorAll(
        ".report-section:not(#stockReportSection)"
    ).forEach(section => section.hidden = true);

    document.querySelector(".page-header h1").textContent =
        "Stock Status Report";
}

console.log("Reports container:", reportsContainer);
console.log(
    "Daily sales section:",
    document.getElementById("dailySalesReconciliationSection")
);
if (isCashier) {
    reportsContainer.querySelectorAll(
        ".report-section"
    ).forEach(section => section.hidden = true);

    document.getElementById(
        "dailySalesReconciliationSection"
    ).hidden = false;

    document.querySelector(".page-header h1").textContent =
        "Daily Sales Report";
}

// Display welcome message
const welcomeMessage = document.getElementById("welcomeMessage");

if (welcomeMessage) {
    welcomeMessage.textContent = isCashier
        ? `Daily Sales Report — ${fullName || "Cashier"}`
        : isStorekeeper
            ? `Stock Report — ${fullName || "Storekeeper"}`
            : `Admin Reports — ${fullName || "Admin"}`;
}

setupNavigation();

// Logout
document.getElementById("logoutButton").addEventListener("click", function () {
    localStorage.clear();
    window.location.href = "index.html";
});

// Fetch data from the backend
async function fetchReport(endpoint) {
    const response = await fetch(`${API_BASE_URL}${endpoint}`, {
        method: "GET",
        headers: {
            "Authorization": `Bearer ${sessionToken}`
        }
    });

    if (!response.ok) {
        throw new Error(`Request failed: ${endpoint} (${response.status})`);
    }

    return response.json();
}

async function loadStockReport() {
    const tbody = document.getElementById("stockReportTableBody");
    const message = document.getElementById("stockReportMessage");

    try {
        const data = await fetchReport("/stock-report");
        const books = data.books ?? [];

        tbody.replaceChildren();

        if (books.length === 0) {
            message.textContent = "All books are adequately stocked.";
            return;
        }

        message.textContent = `${books.length} book(s) need restocking.`;

        books.forEach(book => {
        const row = document.createElement("tr");

        const titleCell = document.createElement("td");
        titleCell.textContent = book.title ?? "Untitled";
        row.appendChild(titleCell);

        [book.quantity, book.minimum_stock].forEach(value => {
            const cell = document.createElement("td");
            cell.textContent = Number(value ?? 0).toLocaleString("en-NG");
            row.appendChild(cell);
        });

        const statusCell = document.createElement("td");
        const badge = document.createElement("span");

        const isOutOfStock = book.status === "Out of stock";
        badge.className = `stock-status ${isOutOfStock ? "out" : "low"}`;
        badge.textContent = book.status ?? "Unknown";

        statusCell.appendChild(badge);
        row.appendChild(statusCell);

        tbody.appendChild(row);
    });

    } catch (error) {
        console.error("Failed to load stock report:", error);
        tbody.replaceChildren();

        const row = document.createElement("tr");
        const cell = document.createElement("td");
        cell.colSpan = 4;
        cell.textContent = "Unable to load the stock report.";
        row.appendChild(cell);
        tbody.appendChild(row);
    }
}

// Daily Sales Report
async function loadDailySalesReport() {
    const status = document.getElementById("dailySalesReportStatus");
    const tableBody = document.getElementById("dailySalesReportBody");
    const totalCopies = document.getElementById("dailySalesTotalCopies");
    const totalRevenue = document.getElementById("dailySalesTotalRevenue");

    status.textContent = "Loading daily sales report...";
    tableBody.replaceChildren();
    totalCopies.textContent = "0";
    totalRevenue.textContent = "₦0.00";

    try {
        const report = await fetchReport("/daily-stock-report");

        if (report.message) {
            status.textContent = report.message;
            return;
        }

        const reportTime = report.created_at.split(" ")[1];

        status.textContent =
            `Report date: ${report.report_date} | Time: ${reportTime}`;

        if (!report.items || report.items.length === 0) {
            const row = document.createElement("tr");
            const cell = document.createElement("td");

            cell.colSpan = 4;
            cell.textContent = "No sales recorded for this report.";

            row.appendChild(cell);
            tableBody.appendChild(row);
        } else {
            report.items.forEach(item => {
                const row = document.createElement("tr");

                const values = [
                    item.book_title,
                    item.copies_sold,
                    formatCurrency(item.unit_price),
                    formatCurrency(item.revenue)
                ];

                values.forEach(value => {
                    const cell = document.createElement("td");
                    cell.textContent = value;
                    row.appendChild(cell);
                });

                tableBody.appendChild(row);
            });
        }

        totalCopies.textContent = report.total_copies;
        totalRevenue.textContent = formatCurrency(report.total_revenue);

    } catch (error) {
        console.error("Failed to load daily sales report:", error);
        status.textContent = error.message;
    }
}

// Format amounts as Nigerian Naira
function formatCurrency(amount) {
    return new Intl.NumberFormat("en-NG", {
        style: "currency",
        currency: "NGN",
        maximumFractionDigits: 2
    }).format(amount ?? 0);
}

// Chart function
let salesPerformanceChartInstance = null;

function renderDailySalesCharts(dailySales) {
    const labels = dailySales.map(item => item.date);

    const revenueValues = dailySales.map(
        item => Number(item.revenue ?? 0)
    );

    const profitValues = dailySales.map(
        item => Number(item.gross_profit ?? 0)
    );

    const canvas = document.getElementById("salesPerformanceChart");

    if (salesPerformanceChartInstance) {
        salesPerformanceChartInstance.destroy();
    }

    salesPerformanceChartInstance = new Chart(canvas, {
        type: "line",

        data: {
            labels: labels,

            datasets: [
                {
                    label: "Revenue (₦)",
                    data: revenueValues,
                    borderColor: "#2563eb",
                    backgroundColor: "rgba(37, 99, 235, 0.10)",
                    borderWidth: 2,
                    pointRadius: 4,
                    pointHoverRadius: 6,
                    tension: 0.3,
                    fill: false
                },
                {
                    label: "Gross Profit (₦)",
                    data: profitValues,
                    borderColor: "#16a34a",
                    backgroundColor: "rgba(22, 163, 74, 0.10)",
                    borderWidth: 2,
                    pointRadius: 4,
                    pointHoverRadius: 6,
                    tension: 0.3,
                    fill: false
                }
            ]
        },

        options: {
            responsive: true,
            maintainAspectRatio: false,

            interaction: {
                intersect: false,
                mode: "index"
            },

            plugins: {
                legend: {
                    display: true,
                    position: "top"
                },

                tooltip: {
                    callbacks: {
                        label: context =>
                            `${context.dataset.label.replace(" (₦)", "")}: ${
                                formatCurrency(context.parsed.y)
                            }`
                    }
                }
            },

            scales: {
                x: {
                    title: {
                        display: true,
                        text: "Date"
                    }
                },

                y: {
                    beginAtZero: true,

                    title: {
                        display: true,
                        text: "Amount (₦)"
                    },

                    ticks: {
                        callback: value =>
                            `₦${Number(value).toLocaleString("en-NG")}`
                    }
                }
            }
        }
    });
}

// Load sales summary
async function loadSalesSummary() {
    try {
        const data = await fetchReport("/reports/sales-summary");
        renderDailySalesCharts(data.daily_sales ?? []);
        

        document.getElementById("transactionCount").textContent =
            Number(data.transaction_count ?? 0).toLocaleString();

        document.getElementById("copiesSold").textContent =
            Number(data.copies_sold ?? 0).toLocaleString();

        document.getElementById("totalRevenue").textContent =
            formatCurrency(data.total_revenue);

        document.getElementById("grossProfit").textContent =
            formatCurrency(data.gross_profit);

        const unknownCostNotice =
            document.getElementById("unknownCostNotice");

        const unknownCopies = Number(data.copies_with_unknown_cost ?? 0);

        unknownCostNotice.textContent = unknownCopies > 0
            ? `${unknownCopies.toLocaleString()} copies have no recorded cost price, so their profit cannot be calculated.`
            : "";

    } catch (error) {
        console.error("Failed to load sales summary:", error);

        document.getElementById("reportError").textContent =
            "Unable to load the sales summary. Please try again.";
    }
}

// Category Chart
let categoryChartInstance = null;

async function loadCategoryReport() {
    const sortBy = document.getElementById("categorySort").value;

    try {
        const data = await fetchReport(
            `/reports/best-sellers/categories?sort_by=${encodeURIComponent(sortBy)}`
        );

        // Support the endpoint's categories array.
        const categories = data.categories ?? [];

        const labels = categories.map(item => item.category);
        const values = categories.map(category => {
            if (sortBy === "revenue") {
                return Number(category.total_revenue ?? 0);
            }

            if (sortBy === "profit") {
                return Number(category.gross_profit ?? 0);
            }

            return Number(category.copies_sold ?? 0);
        });

        const canvas = document.getElementById("categoryChart");

        if (categoryChartInstance) {
            categoryChartInstance.destroy();
        }

        categoryChartInstance = new Chart(canvas, {
            type: "bar",

            data: {
                labels,
                datasets: [{
                    label: sortBy === "revenue"
                        ? "Revenue (₦)"
                        : sortBy === "profit"
                            ? "Gross Profit (₦)"
                            : "Copies Sold",
                    data: values,
                    backgroundColor: "#2563eb",
                    borderRadius: 5
                }]
            },

            options: {
                indexAxis: "y",
                responsive: true,
                maintainAspectRatio: false,

                plugins: {
                    legend: {
                        display: false
                    },

                    tooltip: {
                        callbacks: {
                            label: context => {
                                if (sortBy === "revenue") {
                                    return `Revenue: ${formatCurrency(context.parsed.x)}`;
                                }

                                if (sortBy === "profit") {
                                    return `Gross Profit: ${formatCurrency(context.parsed.x)}`;
                                }

                                return `Copies sold: ${context.parsed.x.toLocaleString("en-NG")}`;
                            }
                        }
                    }
                },

                scales: {
                    x: {
                        beginAtZero: true,
                        ticks: {
                            callback: value =>
                                sortBy === "revenue" || sortBy === "profit"
                                    ? `₦${Number(value).toLocaleString("en-NG")}`
                                    : Number(value).toLocaleString("en-NG")
                        }
                    }
                }
            }
        });

    } catch (error) {
        console.error("Failed to load category report:", error);

        document.getElementById("reportError").textContent =
            "Unable to load the best-selling categories report.";
    }
}

document.getElementById("categorySort").addEventListener(
    "change",
    loadCategoryReport
);

// Best Selling Books Chart
let bookChartInstance = null;

async function loadBestSellingBooks() {
    const startDate = document.getElementById("startDate").value;
    const endDate = document.getElementById("endDate").value;
    const sortBy = document.getElementById("bookSort").value;
    const limitInput = document.getElementById("bookLimit");
    const limit = Number(limitInput.value);

    if (!Number.isInteger(limit) || limit < 1 || limit > 100) {
        document.getElementById("bookReportMessage").textContent =
            "Enter a whole number between 1 and 100.";
        return;
    }

    const params = new URLSearchParams({
        sort_by: sortBy,
        limit: String(limit)
    });

    if (startDate) {
        params.set("start_date", startDate);
    }

    if (endDate) {
        params.set("end_date", endDate);
    }

    const message = document.getElementById("bookReportMessage");
    message.textContent = "";

    try {
        const data = await fetchReport(
            `/reports/best-sellers/books?${params.toString()}`
        );

        const books = data.books ?? [];

        if (bookChartInstance) {
            bookChartInstance.destroy();
            bookChartInstance = null;
        }

        if (books.length === 0) {
            message.textContent = "No sales found for the selected filters.";
            return;
        }

        const labels = books.map(book => book.title);
        const values = books.map(book => {
            if (sortBy === "revenue") {
                return Number(book.total_revenue ?? 0);
            }

            if (sortBy === "profit") {
                return Number(book.gross_profit ?? 0);
            }

            return Number(book.copies_sold ?? 0);
        });

        bookChartInstance = new Chart(
            document.getElementById("bookChart"),
            {
                type: "bar",

                data: {
                    labels,
                    datasets: [{
                        label: sortBy === "revenue"
                            ? "Revenue (₦)"
                            : sortBy === "profit"
                                ? "Gross Profit (₦)"
                                : "Copies Sold",
                        data: values,
                        backgroundColor: "#7c3aed",
                        borderRadius: 5
                    }]
                },

                options: {
                    indexAxis: "y",
                    responsive: true,
                    maintainAspectRatio: false,

                    plugins: {
                        legend: {
                            display: false
                        },

                        tooltip: {
                            callbacks: {
                                label: context => {
                                    const book = books[context.dataIndex];
                                    const category = book.category || "Uncategorized";

                                    let valueLabel;

                                    if (sortBy === "revenue") {
                                        valueLabel = 
                                            `Revenue: ${formatCurrency(context.parsed.x)}`;
                                    } else if (sortBy === "profit") {
                                        valueLabel = 
                                            `Gross Profit: ${formatCurrency(context.parsed.x)}`;
                                    } else {
                                        valueLabel = 
                                            `Copies sold: ${Number(context.parsed.x).toLocaleString("en-NG")}`;
                                    }

                                    return [
                                        `Category: ${category}`,
                                        valueLabel
                                    ];
                                }
                            }
                        }
                    },

                    scales: {
                        x: {
                            beginAtZero: true,
                            ticks: {
                                callback: value => {
                                    if (sortBy === "revenue" || sortBy === "profit") {
                                        return `₦${Number(value).toLocaleString("en-NG")}`;
                                    }

                                    return Number(value).toLocaleString("en-NG");
                                }
                            }
                        }
                    }
                }
            }
        );

    } catch (error) {
        console.error("Failed to load best-selling books:", error);
        message.textContent = "Unable to load the best-selling books report.";
    }
}

document.getElementById("applyFilters").addEventListener(
    "click",
    loadBestSellingBooks
);
document.getElementById("clearFilters").addEventListener("click", () => {
    document.getElementById("startDate").value = "";
    document.getElementById("endDate").value = "";
    document.getElementById("bookLimit").value = "10";


    loadBestSellingBooks();
});
document.getElementById("bookSort").addEventListener(
    "change", 
    loadBestSellingBooks
);

// Start loading the summary
if (isAdmin || isStorekeeper) {
    loadStockReport();
}

if (isAdmin) {
    loadSalesSummary();
    loadCategoryReport();
    loadBestSellingBooks();
}

if (isCashier) {
    loadDailySalesReport();
}