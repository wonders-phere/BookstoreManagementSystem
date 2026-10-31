
const API_URL = "http://localhost:18080";

const sessionToken = localStorage.getItem("sessionToken");

const changePasswordForm = document.getElementById("changePasswordForm");
const changePasswordMessage = document.getElementById("changePasswordMessage");
const changePasswordButton = document.getElementById("changePasswordButton");

if (!sessionToken) {
    window.location.href = "index.html";
}

// helper function to control feedback
function showPasswordMessage(message, type = "error") {
    changePasswordMessage.textContent = message;
    changePasswordMessage.className = `form-message ${type}`;
}

changePasswordForm.addEventListener("submit", async function (event) {
    event.preventDefault();

    const currentPassword =
        document.getElementById("currentPassword").value;

    const newPassword =
        document.getElementById("newPassword").value;

    const confirmPassword =
        document.getElementById("confirmPassword").value;

    changePasswordMessage.textContent = "";

    if (newPassword !== confirmPassword) {
        showPasswordMessage("The new passwords do not match.");
        return;
    }

    if (newPassword.length < 8) {
        changePasswordMessage.textContent =
            "Your new password must be at least 8 characters.";
        return;
    }

    if (currentPassword === newPassword) {
        changePasswordMessage.textContent =
            "Your new password must differ from your current password.";
        return;
    }

    changePasswordButton.disabled = true;
    changePasswordButton.textContent = "Changing password...";

    try {
        const response = await fetch(`${API_URL}/change-password`, {
            method: "POST",
            headers: {
                "Content-Type": "application/json",
                "Authorization": `Bearer ${sessionToken}`
            },
            body: JSON.stringify({
                current_password: currentPassword,
                new_password: newPassword,
                confirm_password: confirmPassword
            })
        });

        const message = await response.text();

        if (!response.ok) {
            changePasswordMessage.textContent =
                message || "Unable to change password.";
            return;
        }

        showPasswordMessage(
            "Password changed successfully. Redirecting to login...",
            "success"
        );

        // Clear the old session and require a fresh login.
        [
            "sessionToken",
            "userRole",
            "username",
            "fullName",
            "userId",
            "mustChangePassword"
        ].forEach(key => localStorage.removeItem(key));

        changePasswordForm.reset();

        window.setTimeout(() => {
            window.location.href = "index.html";
        }, 1200);

    } catch (error) {
        console.error("Password change error:", error);

        changePasswordMessage.textContent =
            "Unable to connect to the server. Please try again.";
    } finally {
        changePasswordButton.disabled = false;
        changePasswordButton.textContent = "Change Password";
    }
});
