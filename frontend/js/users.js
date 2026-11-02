const API_URL = "http://localhost:18080";

const sessionToken = localStorage.getItem("sessionToken");
const userRole = localStorage.getItem("userRole");
const currentUserId = localStorage.getItem("userId");

const usersTableBody = document.getElementById("usersTableBody");
const usersMessage = document.getElementById("usersMessage");
const userSearch = document.getElementById("userSearch");

const userModal = document.getElementById("userModal");
const userForm = document.getElementById("userForm");
const userModalTitle = document.getElementById("userModalTitle");
const userFormMessage = document.getElementById("userFormMessage");

const userActionModal = document.getElementById("userActionModal");
const userActionTitle = document.getElementById("userActionTitle");
const userActionDescription = document.getElementById("userActionDescription");
const userActionMessage = document.getElementById("userActionMessage");

const userStatusFilter = document.getElementById("userStatusFilter");

let users = [];
let editingUserId = null;
let pendingAction = null;


// Page access
if (!sessionToken) {
    window.location.href = "index.html";
} else if (userRole !== "admin") {
    window.location.href = "dashboard.html";
} else {
    setupNavigation();
    loadUsers();
}


// Page-local logout
document.getElementById("logoutButton")?.addEventListener("click", function () {
    localStorage.clear();
    window.location.href = "index.html";
});


// API helpers
async function readResponse(response) {
    const text = await response.text();

    if (!text) {
        return {};
    }

    try {
        return JSON.parse(text);
    } catch {
        return { message: text };
    }
}

async function apiRequest(endpoint, options = {}) {
    const response = await fetch(`${API_URL}${endpoint}`, {
        ...options,
        headers: {
            "Authorization": `Bearer ${sessionToken}`,
            ...(options.body ? { "Content-Type": "application/json" } : {}),
            ...options.headers
        }
    });

    const data = await readResponse(response);

    if (!response.ok) {
        throw new Error(
            data.message || data.error || `Request failed (${response.status}).`
        );
    }

    return data;
}


// Load users
async function loadUsers() {
    usersMessage.classList.remove("users-message--password");
    usersMessage.textContent = "Loading users...";

    try {
        const data = await apiRequest("/users");

        users = Array.isArray(data) ? data : data.users || [];

        renderUsers();
        usersMessage.textContent = users.length
            ? ""
            : "No users found.";
    } catch (error) {
        usersMessage.textContent = error.message;
    }
}


// Display users
function renderUsers() {
    const searchTerm = userSearch.value.trim().toLowerCase();
    const statusFilter = userStatusFilter.value;

    const filteredUsers = users.filter(user => {
        const isActive =
            user.is_active === true ||
            user.is_active === 1 ||
            user.is_active === "1";

        const matchesStatus =
            statusFilter === "all" ||
            (statusFilter === "active" && isActive) ||
            (statusFilter === "inactive" && !isActive);

        const searchableText = [
            user.full_name,
            user.username,
            user.role,
            user.phone_number
        ].join(" ").toLowerCase();

        return matchesStatus && searchableText.includes(searchTerm);
    }).sort((a, b) =>
        (a.full_name || "").localeCompare(
            b.full_name || "",
            undefined,
            { sensitivity: "base" }
        )
    );

    usersTableBody.replaceChildren();

    filteredUsers.forEach(user => {
        const isActive =
            user.is_active === true ||
            user.is_active === 1 ||
            user.is_active === "1";

        const row = document.createElement("tr");

        const values = [
            user.full_name,
            user.username,
            user.role,
            user.phone_number || "—",
            formatDate(user.created_at)
        ];

        values.forEach(value => {
            const cell = document.createElement("td");
            cell.textContent = value ?? "—";
            row.appendChild(cell);
        });

        const actionsCell = document.createElement("td");

        if (isActive) {
            actionsCell.append(
                createActionButton("Edit", "edit", user),
                createActionButton("Reset Password", "reset", user),
                createActionButton("Deactivate", "delete", user)
            );
        } else {
            actionsCell.append(
                createActionButton("Activate", "activate", user)
            );
        }

        row.appendChild(actionsCell);
        usersTableBody.appendChild(row);
    });

    if (filteredUsers.length === 0) {
        usersMessage.textContent = users.length === 0
            ? "No users found."
            : "No users match the selected filter and search.";
    } else {
        usersMessage.textContent = "";
    }
}

function formatDate(value) {
    if (!value) {
        return "—";
    }

    const date = new Date(value);

    return Number.isNaN(date.getTime())
        ? value
        : date.toLocaleDateString();
}

function createActionButton(label, action, user) {
    const button = document.createElement("button");

    button.type = "button";
    if (action === "reset") {
        button.innerHTML = "Reset<br>Password";
    } else {
        button.textContent = label;
    }
    button.dataset.action = action;
    button.dataset.userId = user.user_id;

    button.addEventListener("click", () => {
        if (action === "edit") {
            openEditModal(user);
        } else if (action === "reset") {
            openActionModal(
                "Reset Password",
                `Reset the password for ${user.full_name}? Their existing sessions will be revoked.`,
                () => resetUserPassword(user)
            );
        } else if (action === "delete") {
            openActionModal(
                "Deactivate User",
                `Deactivate ${user.full_name}? ${user.username} will no longer have access to the system.`,
                () => deleteUser(user)
            );
        } else if (action === "activate") {
            openActionModal(
                "Activate User",
                `Reactivate ${user.full_name}? ${user.username} will regain access to the system.`,
                () => activateUser(user)
            );
        }
    });

    return button;
}


// Add user
const showAddUserButton = document.getElementById("showAddUserButton");

showAddUserButton?.addEventListener("click", openAddModal);

function openAddModal() {
    editingUserId = null;
    userForm.reset();

    userModalTitle.textContent = "Add User";
    document.getElementById("saveUserButton").textContent = "Create User";
    userFormMessage.textContent = "";

    userModal.style.display = "flex";
}

function openEditModal(user) {
    editingUserId = user.user_id;

    document.getElementById("fullName").value = user.full_name || "";
    document.getElementById("username").value = user.username || "";
    document.getElementById("userRoleSelect").value = user.role || "cashier";
    document.getElementById("phoneNumber").value = user.phone_number || "";

    userModalTitle.textContent = "Edit User";
    document.getElementById("saveUserButton").textContent = "Save Changes";
    userFormMessage.textContent = "";

    userModal.style.display = "flex";
}

function closeUserModal() {
    userModal.style.display = "none";
    userForm.reset();
    userFormMessage.textContent = "";
    editingUserId = null;

    document.getElementById("saveUserButton").disabled = false;
    document.getElementById("saveUserButton").textContent = "Create User";
}

document.getElementById("cancelUserButton")
    ?.addEventListener("click", closeUserModal);


// Save user
userForm.addEventListener("submit", async function (event) {
    event.preventDefault();

    const userData = {
        full_name: document.getElementById("fullName").value.trim(),
        username: document.getElementById("username").value.trim(),
        role: document.getElementById("userRoleSelect").value,
        phone_number: document.getElementById("phoneNumber").value.trim()
    };

    if (!userData.full_name || !userData.username || !userData.role) {
        userFormMessage.textContent =
            "Please complete all required fields.";
        return;
    }

    if (/\s/.test(userData.username)) {
        userFormMessage.textContent =
            "Username cannot contain spaces.";
        return;
    }

    const isEditing = editingUserId !== null;
    const endpoint = isEditing
        ? `/users/${editingUserId}`
        : "/users";

    const method = isEditing ? "PUT" : "POST";

    const saveButton = document.getElementById("saveUserButton");
    saveButton.disabled = true;
    userFormMessage.textContent = "Saving user...";

    try {
        const result = await apiRequest(endpoint, {
            method,
            body: JSON.stringify(userData)
        });

        closeUserModal();
        await loadUsers();

        if (isEditing) {
            usersMessage.textContent = "User updated successfully.";
        } else {
            usersMessage.textContent =
                `User created successfully. Temporary password: ${result.initial_password}`;

            usersMessage.classList.add("users-message--password");
        }
    } catch (error) {
        userFormMessage.textContent = error.message;
    } finally {
        saveButton.disabled = false;
    }
});


// Confirmation modal
function openActionModal(title, description, action) {
    userActionTitle.textContent = title;
    userActionDescription.textContent = description;
    userActionMessage.textContent = "";
    pendingAction = action;
    userActionModal.style.display = "flex";
}

function closeActionModal() {
    userActionModal.style.display = "none";
    userActionMessage.textContent = "";
    pendingAction = null;
}

document.getElementById("cancelUserActionButton")
    ?.addEventListener("click", closeActionModal);

document.getElementById("confirmUserActionButton")
    ?.addEventListener("click", async function () {
        if (!pendingAction) {
            return;
        }

        const confirmButton =
            document.getElementById("confirmUserActionButton");

        confirmButton.disabled = true;
        userActionMessage.textContent = "Processing...";

        try {
            await pendingAction();
            closeActionModal();
            await loadUsers();
        } catch (error) {
            userActionMessage.textContent = error.message;
        } finally {
            confirmButton.disabled = false;
        }
    });


// Reset a user's password
async function resetUserPassword(user) {
    const result = await apiRequest(
        `/users/${user.user_id}/reset-password`,
        { method: "POST" }
    );

    if (String(user.user_id) === String(currentUserId)) {
        localStorage.clear();
        window.location.href = "index.html";
        return;
    }

    usersMessage.textContent =
        `Password reset for ${user.full_name}. ` +
        `Temporary password: ${result.initial_password}. ` +
        "They must log in again and change their password.";
}


// Delete a user
async function deleteUser(user) {
    if (String(user.user_id) === String(currentUserId)) {
        throw new Error("You cannot delete your own account.");
    }

    await apiRequest(`/users/${user.user_id}`, {
        method: "DELETE"
    });

    usersMessage.textContent =
        `${user.full_name} was deleted successfully.`;
}

// Activate a user
async function activateUser(user) {
    await apiRequest(`/users/${user.user_id}/activate`, {
        method: "POST"
    });

    usersMessage.textContent =
        `${user.full_name} was activated successfully.`;
}


// Search and refresh
userSearch.addEventListener("input", renderUsers);
userStatusFilter.addEventListener("change", renderUsers);

document.getElementById("refreshUsersButton")
    ?.addEventListener("click", loadUsers);