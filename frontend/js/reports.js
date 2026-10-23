
const sessionToken = localStorage.getItem("sessionToken");
const role = localStorage.getItem("userRole");
const fullName = localStorage.getItem("fullName");

const API_BASE_URL = "http://localhost:18080";

// Authentication and role checks
if (!sessionToken) {
    window.location.href = "index.html";
}

if (role !== "admin") {
    window.location.href = "dashboard.html";
}

// Display welcome message
const welcomeMessage = document.getElementById("welcomeMessage");

if (welcomeMessage) {
    welcomeMessage.textContent = `Admin Reports — ${fullName || "Admin"}`;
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

// Format amounts as Nigerian Naira
function formatCurrency(amount) {
    return new Intl.NumberFormat("en-NG", {
        style: "currency",
        currency: "NGN",
        maximumFractionDigits: 2
    }).format(amount ?? 0);
}

// Chart function


let revenueChartInstance = null;
let profitChartInstance = null;

function renderDailySalesCharts(dailySales) {
    const labels = dailySales.map(item => item.date);

    const revenueValues = dailySales.map(
        item => Number(item.revenue ?? 0)
    );

    const profitValues = dailySales.map(
        item => Number(item.gross_profit ?? 0)
    );

    // Revenue chart
    const revenueCanvas = document.getElementById("revenueChart");

    if (revenueChartInstance) {
        revenueChartInstance.destroy();
    }

    revenueChartInstance = new Chart(revenueCanvas, {
        type: "line",
        data: {
            labels: labels,
            datasets: [{
                label: "Daily Revenue (₦)",
                data: revenueValues,
                borderColor: "#2563eb",
                backgroundColor: "rgba(37, 99, 235, 0.12)",
                fill: true,
                tension: 0.3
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
                    display: true
                },
                tooltip: {
                    callbacks: {
                        label: context =>
                            `Revenue: ${formatCurrency(context.parsed.y)}`
                    }
                }
            },
            scales: {
                y: {
                    beginAtZero: true,
                    ticks: {
                        callback: value =>
                            `₦${Number(value).toLocaleString("en-NG")}`
                    }
                }
            }
        }
    });

    // Gross profit chart
    const profitCanvas = document.getElementById("profitChart");

    if (profitChartInstance) {
        profitChartInstance.destroy();
    }

    profitChartInstance = new Chart(profitCanvas, {
        type: "line",
        data: {
            labels: labels,
            datasets: [{
                label: "Daily Gross Profit (₦)",
                data: profitValues,
                borderColor: "#16a34a",
                backgroundColor: "rgba(22, 163, 74, 0.12)",
                fill: true,
                tension: 0.3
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
                    display: true
                },
                tooltip: {
                    callbacks: {
                        label: context =>
                            `Gross profit: ${formatCurrency(context.parsed.y)}`
                    }
                }
            },
            scales: {
                y: {
                    beginAtZero: true,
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

// Start loading the summary
loadSalesSummary();
