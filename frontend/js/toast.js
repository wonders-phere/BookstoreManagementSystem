let toastTimeout;

function showToast(message, type = "success", duration = 2500) {
    let toast = document.getElementById("appToast");

    if (!toast) {
        toast = document.createElement("div");
        toast.id = "appToast";
        toast.className = "app-toast";
        toast.setAttribute("role", "status");
        toast.setAttribute("aria-live", "polite");
        document.body.appendChild(toast);
    }

    clearTimeout(toastTimeout);

    toast.textContent = message;
    toast.className = `app-toast ${type} show`;

    toastTimeout = setTimeout(() => {
        toast.classList.remove("show");
    }, duration);
}