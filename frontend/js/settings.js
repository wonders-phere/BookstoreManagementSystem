const sessionToken = localStorage.getItem("sessionToken");
const role = localStorage.getItem("userRole");

const API_BASE_URL = "http://localhost:18080";

const timeInput = document.getElementById("endOfDayTime");
const settingsForm = document.getElementById("settingsForm");
const saveButton = document.getElementById("saveSettingsButton");
const message = document.getElementById("settingsMessage");
const toast = document.getElementById("settingsToast");

let toastTimeout;

if (!sessionToken) {
    window.location.href = "index.html";
} else if (role !== "admin") {
    window.location.href = "dashboard.html";
} else {
    setupNavigation();

    settingsForm.addEventListener("submit", saveSettings);

    loadSettings();
}


// TOAST NOTIFICATION
function showToast(text, type = "success") {

    clearTimeout(toastTimeout);

    toast.textContent = text;
    toast.className = `settings-toast ${type} show`;

    toastTimeout = setTimeout(() => {
        toast.classList.remove("show");
    }, 2500);
}


// LOAD SETTINGS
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


// SAVE SETTINGS
async function saveSettings(event) {

    event.preventDefault();

    if (!timeInput.value) {
        showToast("Please select a report time.", "error");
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

        message.textContent = "";

        showToast("Settings saved successfully.", "success");

    } catch (error) {

        console.error("Failed to save settings:", error);

        message.textContent = "";

        showToast(
            "Unable to save settings. Please try again.",
            "error"
        );

    } finally {

        saveButton.disabled = false;
    }
}