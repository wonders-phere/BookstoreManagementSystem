const sessionToken = localStorage.getItem("sessionToken");
const role = localStorage.getItem("userRole");
const username = localStorage.getItem("username");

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

// Role visibility
if (isStorekeeper) {
    reportsContainer.querySelectorAll(
        ".report-section:not(#stockReportSection)"
    ).forEach(section => section.hidden = true);

    document.querySelector(".dashboard-header h1").textContent =
        "Stock Status Report";
}

if (isCashier) {
    reportsContainer.querySelectorAll(
        ".report-section"
    ).forEach(section => section.hidden = true);

    document.getElementById(
        "dailySalesReconciliationSection"
    ).hidden = false;

    document.querySelector(".dashboard-header h1").textContent =
        "Daily Sales Report";
}

// Welcome message
const welcomeMessage = document.getElementById("welcomeMessage");

if (welcomeMessage) {
    welcomeMessage.textContent = isCashier
        ? `Daily Sales Report — ${username || "Cashier"}`
        : isStorekeeper
            ? `Stock Report — ${username || "Storekeeper"}`
            : `Admin Reports — ${username || "Admin"}`;
}

setupNavigation();


// --------------------------------------------------
// General helpers
// --------------------------------------------------

async function fetchReport(endpoint) {
    const response = await fetch(`${API_BASE_URL}${endpoint}`, {
        method: "GET",
        headers: {
            Authorization: `Bearer ${sessionToken}`
        }
    });

    if (!response.ok) {
        throw new Error(
            `Request failed: ${endpoint} (${response.status})`
        );
    }

    return response.json();
}

function formatCurrency(amount) {
    return new Intl.NumberFormat("en-NG", {
        style: "currency",
        currency: "NGN",
        maximumFractionDigits: 2
    }).format(amount ?? 0);
}

// Format a local date as YYYY-MM-DD
function formatDateInput(date) {
    const year = date.getFullYear();
    const month = String(date.getMonth() + 1).padStart(2, "0");
    const day = String(date.getDate()).padStart(2, "0");

    return `${year}-${month}-${day}`;
}

// Convert YYYY-MM-DD into a local Date object
function parseLocalDate(dateString) {
    const [year, month, day] = dateString.split("-").map(Number);

    return new Date(year, month - 1, day);
}

// Get the default 30-calendar-day range, including today
function getDefaultDateRange() {
    const end = new Date();
    const start = new Date(end);

    start.setDate(start.getDate() - 29);

    return {
        startDate: formatDateInput(start),
        endDate: formatDateInput(end)
    };
}


// --------------------------------------------------
// Stock Status Report
// --------------------------------------------------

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

        message.textContent =
            `${books.length} book(s) need restocking.`;

        books.forEach(book => {
            const row = document.createElement("tr");

            const titleCell = document.createElement("td");
            titleCell.textContent = book.title ?? "Untitled";
            row.appendChild(titleCell);

            [book.quantity, book.minimum_stock].forEach(value => {
                const cell = document.createElement("td");

                cell.textContent = Number(value ?? 0)
                    .toLocaleString("en-NG");

                row.appendChild(cell);
            });

            const statusCell = document.createElement("td");
            const badge = document.createElement("span");

            const isOutOfStock = book.status === "Out of stock";

            badge.className =
                `stock-status ${isOutOfStock ? "out" : "low"}`;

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


// --------------------------------------------------
// Daily Sales Reconciliation
// --------------------------------------------------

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

        const reportTime = report.created_at
            ? report.created_at.split(" ")[1]
            : "";

        status.textContent =
            `Report date: ${report.report_date}` +
            (reportTime ? ` | Time: ${reportTime}` : "");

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

        totalCopies.textContent = report.total_copies ?? 0;
        totalRevenue.textContent =
            formatCurrency(report.total_revenue);

    } catch (error) {
        console.error("Failed to load daily sales report:", error);
        status.textContent = "Unable to load the daily sales report.";
    }
}


// --------------------------------------------------
// Sales Summary and Daily Performance
// --------------------------------------------------

const salesStartDate = document.getElementById("salesStartDate");
const salesEndDate = document.getElementById("salesEndDate");

const salesSummaryStatus =
    document.getElementById("salesSummaryStatus");

const salesChartMessage =
    document.getElementById("salesChartMessage");

let dailySalesData = [];
let activeMobileChart = "revenue";

let revenueChartInstance = null;
let profitChartInstance = null;
let mobileSalesChartInstance = null;

// Set initial date range
function setDefaultSalesDates() {
    const range = getDefaultDateRange();

    salesStartDate.value = range.startDate;
    salesEndDate.value = range.endDate;

    salesStartDate.max = range.endDate;
    salesEndDate.max = range.endDate;
}

setDefaultSalesDates();


// Validate the selected sales date range
function validateSalesDates() {
    const startDate = salesStartDate.value;
    const endDate = salesEndDate.value;

    if (!startDate || !endDate) {
        return "Please select both a start date and an end date.";
    }

    if (startDate > endDate) {
        return "Start date cannot be later than end date.";
    }

    return null;
}


// Fill missing dates in the backend response
function fillMissingSalesDates(dailySales, startDate, endDate) {
    const salesByDate = new Map();

    dailySales.forEach(item => {
        salesByDate.set(item.date, {
            date: item.date,
            revenue: Number(item.revenue ?? 0),
            gross_profit: item.gross_profit == null
                ? null
                : Number(item.gross_profit)
        });
    });

    const completeData = [];

    const currentDate = parseLocalDate(startDate);
    const lastDate = parseLocalDate(endDate);

    while (currentDate <= lastDate) {
        const dateString = formatDateInput(currentDate);

        completeData.push(
            salesByDate.get(dateString) ?? {
                date: dateString,
                revenue: 0,
                gross_profit: null
            }
        );

        currentDate.setDate(currentDate.getDate() + 1);
    }

    return completeData;
}


// Destroy existing charts
function destroySalesCharts() {
    if (revenueChartInstance) {
        revenueChartInstance.destroy();
        revenueChartInstance = null;
    }

    if (profitChartInstance) {
        profitChartInstance.destroy();
        profitChartInstance = null;
    }

    if (mobileSalesChartInstance) {
        mobileSalesChartInstance.destroy();
        mobileSalesChartInstance = null;
    }
}


// Shared chart configuration
function createSalesChartConfig(type, label, values, color) {
    const isRevenue = type === "revenue";

    return {
        type: isRevenue ? "bar" : "line",

        data: {
            labels: dailySalesData.map(item => item.date),

            datasets: [{
                label,
                data: values,
                backgroundColor: isRevenue
                    ? "rgba(37, 99, 235, 0.75)"
                    : "rgba(22, 163, 74, 0.12)",
                borderColor: color,
                borderWidth: 2,
                borderRadius: isRevenue ? 4 : 0,
                tension: 0.3,
                fill: !isRevenue,
                spanGaps: false,
                pointRadius: isRevenue ? 0 : 3,
                pointHoverRadius: 5
            }]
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
                    display: false
                },

                tooltip: {
                    callbacks: {
                        label: context => {
                            if (context.parsed.y === null) {
                                return "Gross Profit: No data";
                            }

                            return `${label}: ${formatCurrency(context.parsed.y)}`;
                        }
                    }
                }
            },

            scales: {
                x: {
                    title: {
                        display: true,
                        text: "Date"
                    },

                    ticks: {
                        maxRotation: 45,
                        minRotation: 0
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
    };
}


// Render the charts appropriate to the current screen size
function renderSalesCharts() {
    destroySalesCharts();

    if (dailySalesData.length === 0) {
        salesChartMessage.textContent =
            "No sales data is available for the selected date range.";

        return;
    }

    salesChartMessage.textContent = "";

    const isMobile = window.matchMedia("(max-width: 600px)").matches;

    const revenueValues = dailySalesData.map(
        item => item.revenue
    );

    const profitValues = dailySalesData.map(
        item => item.gross_profit
    );

    if (isMobile) {
        const isRevenue = activeMobileChart === "revenue";

        const config = createSalesChartConfig(
            activeMobileChart,
            isRevenue ? "Revenue" : "Gross Profit",
            isRevenue ? revenueValues : profitValues,
            isRevenue ? "#2563eb" : "#16a34a"
        );

        mobileSalesChartInstance = new Chart(
            document.getElementById("mobileSalesChart"),
            config
        );

    } else {
        revenueChartInstance = new Chart(
            document.getElementById("revenueChart"),
            createSalesChartConfig(
                "revenue",
                "Revenue",
                revenueValues,
                "#2563eb"
            )
        );

        profitChartInstance = new Chart(
            document.getElementById("profitChart"),
            createSalesChartConfig(
                "profit",
                "Gross Profit",
                profitValues,
                "#16a34a"
            )
        );
    }
}


// Mobile chart toggle
document.querySelectorAll(".chart-toggle-btn").forEach(button => {
    button.addEventListener("click", () => {
        activeMobileChart = button.dataset.chart;

        document.querySelectorAll(".chart-toggle-btn").forEach(item => {
            const isActive = item === button;

            item.classList.toggle("active", isActive);
            item.setAttribute("aria-pressed", String(isActive));
        });

        if (window.matchMedia("(max-width: 600px)").matches) {
            renderSalesCharts();
        }
    });
});


// Re-render charts when switching between desktop and mobile layouts
let previousMobileState =
    window.matchMedia("(max-width: 600px)").matches;

window.addEventListener("resize", () => {
    const currentMobileState =
        window.matchMedia("(max-width: 600px)").matches;

    if (currentMobileState !== previousMobileState) {
        previousMobileState = currentMobileState;
        renderSalesCharts();
    }
});


// Fetch sales summary
async function loadSalesSummary() {
    const dateError = validateSalesDates();

    if (dateError) {
        salesSummaryStatus.textContent = dateError;
        return;
    }

    const startDate = salesStartDate.value;
    const endDate = salesEndDate.value;

    const params = new URLSearchParams({
        start_date: startDate,
        end_date: endDate
    });

    salesSummaryStatus.textContent = "Loading sales summary...";
    salesChartMessage.textContent = "";

    document.getElementById("totalRevenue").textContent = "—";
    document.getElementById("grossProfit").textContent = "—";

    try {
        const data = await fetchReport(
            `/reports/sales-summary?${params.toString()}`
        );

        document.getElementById("totalRevenue").textContent =
            formatCurrency(data.total_revenue);

        document.getElementById("grossProfit").textContent =
            formatCurrency(data.gross_profit);

        dailySalesData = fillMissingSalesDates(
            data.daily_sales ?? [],
            startDate,
            endDate
        );

        renderSalesCharts();

        salesSummaryStatus.textContent =
            `Showing results from ${startDate} to ${endDate}.`;

    } catch (error) {
        console.error("Failed to load sales summary:", error);

        salesSummaryStatus.textContent =
            "Unable to load the sales summary. Please try again.";

        salesChartMessage.textContent =
            "Unable to load the sales charts.";

        destroySalesCharts();
    }
}


// Apply sales summary filters
document.getElementById("applySalesFilters").addEventListener(
    "click",
    loadSalesSummary
);


// Reset sales summary filters to the latest 30 days
document.getElementById("clearSalesFilters").addEventListener(
    "click",
    () => {
        setDefaultSalesDates();
        loadSalesSummary();
    }
);


// --------------------------------------------------
// Category Chart
// --------------------------------------------------

let categoryChartInstance = null;

async function loadCategoryReport() {
    const sortBy = document.getElementById("categorySort").value;

    try {
        const data = await fetchReport(
            `/reports/best-sellers/categories?sort_by=${encodeURIComponent(sortBy)}`
        );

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


// --------------------------------------------------
// Best-Selling Books Chart
// --------------------------------------------------

let bookChartInstance = null;

async function loadBestSellingBooks() {
    const startDate = document.getElementById("startDate").value;
    const endDate = document.getElementById("endDate").value;
    const sortBy = document.getElementById("bookSort").value;

    const limitInput = document.getElementById("bookLimit");
    const limit = Number(limitInput.value);

    const message = document.getElementById("bookReportMessage");

    if (!Number.isInteger(limit) || limit < 1 || limit > 100) {
        message.textContent =
            "Enter a whole number between 1 and 100.";
        return;
    }

    if (startDate && endDate && startDate > endDate) {
        message.textContent =
            "Start date cannot be later than end date.";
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
            message.textContent =
                "No sales found for the selected filters.";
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
                                    const category =
                                        book.category || "Uncategorized";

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
                                    if (
                                        sortBy === "revenue" ||
                                        sortBy === "profit"
                                    ) {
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

        message.textContent =
            "Unable to load the best-selling books report.";
    }
}

document.getElementById("applyFilters").addEventListener(
    "click",
    loadBestSellingBooks
);

document.getElementById("clearFilters").addEventListener(
    "click",
    () => {
        document.getElementById("startDate").value = "";
        document.getElementById("endDate").value = "";
        document.getElementById("bookLimit").value = "10";

        loadBestSellingBooks();
    }
);

document.getElementById("bookSort").addEventListener(
    "change",
    loadBestSellingBooks
);


// --------------------------------------------------
// Initial loading
// --------------------------------------------------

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