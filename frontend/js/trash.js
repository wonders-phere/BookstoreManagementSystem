const sessionToken = localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

setupNavigation();

const role = localStorage.getItem("userRole");

const trashMessage = document.getElementById("trashMessage");
const trashTableBody = document.getElementById("trashTableBody");

// Modal elements
const trashModal = document.getElementById("trashModal");
const trashModalTitle = document.getElementById("trashModalTitle");
const trashModalMessage = document.getElementById("trashModalMessage");
const trashModalCancel = document.getElementById("trashModalCancel");
const trashModalConfirm = document.getElementById("trashModalConfirm");

let pendingAction = null;


// MODAL FUNCTIONS
function showTrashModal({
    title,
    message,
    confirmText = "Confirm",
    showCancel = true,
    isDelete = false,
    onConfirm = null
}) {
    trashModalTitle.textContent = title;
    trashModalMessage.textContent = message;

    trashModalConfirm.textContent = confirmText;
    trashModalConfirm.classList.toggle("delete-confirm", isDelete);

    trashModalCancel.style.display = showCancel ? "block" : "none";

    pendingAction = onConfirm;

    trashModal.classList.remove("hidden");
}

function closeTrashModal() {
    trashModal.classList.add("hidden");
    pendingAction = null;
}

trashModalCancel.addEventListener("click", closeTrashModal);

trashModalConfirm.addEventListener("click", async function () {
    if (!pendingAction) {
        closeTrashModal();
        return;
    }

    const action = pendingAction;
    closeTrashModal();

    await action();
});

// TOAST NOTIFICATIONS
const trashToast = document.getElementById("trashToast");

let toastTimeout;

function showToast(message, type = "success") {

    clearTimeout(toastTimeout);

    trashToast.textContent = message;

    trashToast.className = `trash-toast ${type} show`;

    toastTimeout = setTimeout(function () {

        trashToast.classList.remove("show");

    }, 2500);
}

// LOAD TRASH
async function loadTrash() {

    trashMessage.textContent = "Loading deleted books...";
    trashTableBody.replaceChildren();

    try {

        const response = await fetch(
            "http://localhost:18080/trash",
            {
                method: "GET",
                headers: {
                    "Authorization": `Bearer ${sessionToken}`
                }
            }
        );

        const data = await response.json();

        if (!response.ok) {
            trashMessage.textContent = "Failed to load Trash.";
            return;
        }

        displayTrash(data);

    } catch (error) {

        console.error("Failed to load Trash:", error);

        trashMessage.textContent = "Unable to connect to the server.";
    }
}

// DISPLAY TRASH
function displayTrash(bookList) {

    trashTableBody.replaceChildren();

    if (!Array.isArray(bookList)) {
        trashMessage.textContent = "Unable to load deleted books.";
        return;
    }

    if (bookList.length === 0) {
        trashMessage.textContent = "No deleted books found.";
        return;
    }

    bookList.forEach(function (book) {

        const row = document.createElement("tr");

        const values = [
            book.title,
            book.author,
            book.isbn || "-",
            book.category || "-",
            `₦${Number(book.price).toLocaleString()}`,
            book.quantity
        ];

        values.forEach(function (value) {

            const cell = document.createElement("td");

            cell.textContent = value;

            row.appendChild(cell);
        });

        const actionsCell = document.createElement("td");

        const restoreButton = document.createElement("button");

        restoreButton.className = "restore-book-button";
        restoreButton.textContent = "Restore";
        restoreButton.dataset.bookId = book.book_id;

        actionsCell.appendChild(restoreButton);

        if (role === "admin") {

            const deleteButton = document.createElement("button");

            deleteButton.className = "permanent-delete-button";
            deleteButton.textContent = "Delete";
            deleteButton.dataset.bookId = book.book_id;

            actionsCell.appendChild(deleteButton);
        }

        row.appendChild(actionsCell);

        trashTableBody.appendChild(row);
    });

    trashMessage.textContent =
        `${bookList.length} deleted book(s) found.`;
}


// TABLE ACTION HANDLING
trashTableBody.addEventListener("click", function (event) {

    const restoreButton = event.target.closest(".restore-book-button");
    const deleteButton = event.target.closest(".permanent-delete-button");

    if (restoreButton) {

        const bookId = Number(restoreButton.dataset.bookId);

        showTrashModal({
            title: "Restore Book",
            message: "Are you sure you want to restore this book?",
            confirmText: "Restore",
            onConfirm: function () {
                restoreBook(bookId);
            }
        });

        return;
    }

    if (deleteButton && role === "admin") {

        const bookId = Number(deleteButton.dataset.bookId);

        showTrashModal({
            title: "Permanently Delete Book",
            message:
                "This will permanently delete the book. This action cannot be undone. Continue?",
            confirmText: "Delete",
            isDelete: true,
            onConfirm: function () {
                permanentlyDeleteBook(bookId);
            }
        });
    }
});


// RESTORE BOOK
async function restoreBook(bookId) {

    try {

        const response = await fetch(
            `http://localhost:18080/books/${bookId}/restore`,
            {
                method: "POST",
                headers: {
                    "Authorization": `Bearer ${sessionToken}`
                }
            }
        );

        const data = await response.text();

        if (!response.ok) {
            showToast(data || "Failed to restore book.", "error");
            return;
        }

        await loadTrash();

        showToast("Book successfully restored.", "success");

    } catch (error) {

        console.error("Failed to restore book:", error);

        showToast("Unable to connect to the server.", "error");
    }
}


// PERMANENTLY DELETE BOOK
async function permanentlyDeleteBook(bookId) {

    try {

        const response = await fetch(
            `http://localhost:18080/trash/${bookId}`,
            {
                method: "DELETE",
                headers: {
                    "Authorization": `Bearer ${sessionToken}`
                }
            }
        );

        const data = await response.text();

        if (!response.ok) {
            showToast(data || "Failed to permanently delete book.", "error");
            return;
        }

        await loadTrash();

        showToast("Book permanently deleted.", "success");

    } catch (error) {

        console.error(
            "Failed to permanently delete book:",
            error
        );

        showToast("Unable to connect to the server.", "error");
    }
}

loadTrash();