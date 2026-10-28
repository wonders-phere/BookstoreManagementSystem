
const sessionToken = localStorage.getItem("sessionToken");
const role = localStorage.getItem("userRole");
const API_BASE_URL = "http://localhost:18080";

const timeInput = document.getElementById("endOfDayTime");
const settingsForm = document.getElementById("settingsForm");
const saveButton = document.getElementById("saveSettingsButton");
const message = document.getElementById("settingsMessage");

if (!sessionToken) {
    window.location.href = "index.html";
}

if (role !== "admin") {
    window.location.href = "dashboard.html";
}

setupNavigation();

document.getElementById("logoutButton").addEventListener("click", () => {
    localStorage.clear();
    window.location.href = "index.html";
});

async function loadSettings() {
    message.textContent = "Loading settings...";
    timeInput.disabled = true;
    saveButton.disabled = true;

    try {
        const response = await fetch(
            `${API_BASE_URL}/settings/end-of-day`,
            {
                method: "GET",
                headers: {
                    Authorization: `Bearer ${sessionToken}`
                }
            }
        );

        if (!response.ok) {
            throw new Error(`Request failed (${response.status})`);
        }

        const data = await response.json();
        timeInput.value = data.end_of_day_time;
        message.textContent = "";
    } catch (error) {
        console.error("Failed to load settings:", error);
        message.textContent = "Unable to load the saved setting.";
    } finally {
        timeInput.disabled = false;
        saveButton.disabled = false;
    }
}

settingsForm.addEventListener("submit", async event => {
    event.preventDefault();

    if (!timeInput.value) {
        message.textContent = "Please select a report time.";
        return;
    }

    saveButton.disabled = true;
    message.textContent = "Saving...";

    try {
        const response = await fetch(
            `${API_BASE_URL}/settings/end-of-day`,
            {
                method: "PUT",
                headers: {
                    "Content-Type": "application/json",
                    Authorization: `Bearer ${sessionToken}`
                },
                body: JSON.stringify({
                    time: timeInput.value
                })
            }
        );

        if (!response.ok) {
            throw new Error(`Request failed (${response.status})`);
        }

        message.textContent = "Settings saved successfully.";
    } catch (error) {
        console.error("Failed to save settings:", error);
        message.textContent = "Unable to save settings. Please try again.";
    } finally {
        saveButton.disabled = false;
    }
});

loadSettings();