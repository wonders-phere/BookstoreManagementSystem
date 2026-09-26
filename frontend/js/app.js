const loginForm = document.getElementById("loginForm");
const loginMessage = document.getElementById("loginMessage");

loginForm.addEventListener("submit", async function (event) {
    event.preventDefault();

    const username = document.getElementById("username").value.trim();
    const password = document.getElementById("password").value;

    loginMessage.textContent = "Logging in...";

    try {
            const response = await fetch("http://localhost:18080/login", {
            method: "POST",
            headers: {
                "Content-Type": "application/json"
            },
            body: JSON.stringify({
                username: username,
                password: password
            })
            });

            // 1. If the server returned an error (like 401 Unauthorized), catch the raw text string
            if (!response.ok) {
                const errorText = await response.text();
                loginMessage.textContent = errorText || "Invalid username or password.";
                return;
            }

            // 2. If the server returned a success status (200 OK), then parse the data as JSON safely
            const data = await response.json();

            localStorage.setItem("sessionToken", data.token);
            localStorage.setItem("userRole", data.role);
            localStorage.setItem("username", data.username);
            localStorage.setItem("fullName", data.full_name);
            localStorage.setItem("userId", data.user_id);

           loginMessage.textContent = "Login successful.";
            console.log("Logged in as:", data.role);
            // Redirects user to their dashboards
            window.location.href = "dashboard.html";


        }
    catch (error) {
            console.error("Login error:", error);
            loginMessage.textContent =
            "Unable to connect to the server.";
        }
});