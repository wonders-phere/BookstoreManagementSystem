const loginForm = document.getElementById("loginForm");
const loginMessage = document.getElementById("loginMessage");
const loginButton = loginForm.querySelector("button[type='submit']");

loginForm.addEventListener("submit", async function (event) {
    event.preventDefault();

    const username = document.getElementById("username").value.trim();
    const password = document.getElementById("password").value;

    // Prevent repeated submissions
    loginButton.disabled = true;
    loginButton.textContent = "Logging in...";

    loginMessage.textContent = "Please wait...";
    loginMessage.className = "login-message loading";

    try {
        const response = await fetch("http://localhost:18080/login", {
            method: "POST",
            headers: {
                "Content-Type": "application/json"
            },
            body: JSON.stringify({ username, password })
        });

        if (!response.ok) {
            const errorText = await response.text();
            throw new Error(errorText || "Invalid username or password.");
        }

        const data = await response.json();

        localStorage.setItem("sessionToken", data.token);
        localStorage.setItem("userRole", data.role);
        localStorage.setItem("username", data.username);
        localStorage.setItem("fullName", data.full_name);
        localStorage.setItem("userId", data.user_id);
        localStorage.setItem(
            "mustChangePassword",
            String(data.must_change_password)
        );

        loginMessage.textContent = "Login successful.";
        loginMessage.className = "login-message success";

        if (data.must_change_password === true) {
            window.location.href = "change_password.html";
        } else {
            window.location.href = "dashboard.html";
        }

    } catch (error) {
        console.error("Login error:", error);

        loginMessage.textContent =
            error.message || "Unable to connect to the server.";

        loginMessage.className = "login-message error";

    } finally {
        loginButton.disabled = false;
        loginButton.textContent = "Login";
    }
});