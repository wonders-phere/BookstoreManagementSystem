const sessionToken = localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

setupNavigation();
const role = localStorage.getItem("userRole");
let editingBookId = null;
let restockingBookId = null;
let restockInProgress = false;

let deletingBookId = null;

const deleteBookModal = document.getElementById("deleteBookModal");
const deleteBookMessage = document.getElementById("deleteBookMessage");
const confirmDeleteBook = document.getElementById("confirmDeleteBook");
const cancelDeleteBook = document.getElementById("cancelDeleteBook");

const showAddBookButton = document.getElementById("showAddBookButton");
const addBookForm = document.getElementById("addBookForm");
const cancelAddBook = document.getElementById("cancelAddBook");
const addBookSubmitButton = addBookForm.querySelector('button[type="submit"]');
const addBookModal = document.getElementById("addBookModal");
const addBookModalTitle = document.querySelector("#addBookModal h2");
const addBookSuccessMessage = document.getElementById("addBookSuccessMessage");

const restockBookModal = document.getElementById("restockBookModal");
const restockBookForm = document.getElementById("restockBookForm");
const restockBookTitle = document.getElementById("restockBookTitle");
const restockCurrentQuantity = document.getElementById("restockCurrentQuantity");
const restockQuantity = document.getElementById("restockQuantity");
const restockMessage = document.getElementById("restockMessage");
const restockSubmitButton = restockBookForm.querySelector("button[type='submit']");
const cancelRestock = document.getElementById("cancelRestock");


if (role === "admin" || role === "storekeeper") {
    showAddBookButton.style.display = "block";
} else {
    showAddBookButton.style.display = "none";
}

showAddBookButton.addEventListener("click", function () {

    addBookSubmitButton.classList.remove("editing");

    addBookModalTitle.textContent = "Add Book";
    addBookSubmitButton.textContent = "Add Book";

    addBookModal.style.display = "flex";
    showAddBookButton.style.display = "none";
});

cancelAddBook.addEventListener("click", resetAddBookModal);

// Enter moves through through all form fields
addBookForm.addEventListener(
    "keydown",
    function (event) {

        if (event.key !== "Enter") {
            return;
        }

        const fields = Array.from(
            addBookForm.querySelectorAll("input")
        );

        const currentIndex =
            fields.indexOf(document.activeElement);

        if (currentIndex === -1) {
            return;
        }

        event.preventDefault();

        const nextField =
            fields[currentIndex + 1];

        if (nextField) {
            nextField.focus();
        } else {
            addBookForm.requestSubmit();
        }
    }
);

// Add Book Form Submission
addBookForm.addEventListener(
    "submit",
    async function (event) {

        event.preventDefault();

        const title = document.getElementById("bookTitle").value.trim();

        const author = document.getElementById("bookAuthor").value.trim();

        const isbn = document.getElementById("bookIsbn").value.trim();

        const category = document.getElementById("bookCategory").value.trim();

        const price = document.getElementById("bookPrice").value;
        
        const costPrice = document.getElementById("bookCostPrice").value;

        const quantity = document.getElementById("bookQuantity").value;

        const minimumStock = document.getElementById("bookMinimumStock").value;

        if (
            price === "" ||
            costPrice === "" ||
            Number(price) < 0 ||
            Number(costPrice) < 0
            ) {
                addBookSuccessMessage.textContent =
                    "Selling price and cost price must be non-negative.";
                return;
            }

        const isEditing = editingBookId !== null;

        try {

            const url = editingBookId === null
                ? "http://localhost:18080/books"
                : `http://localhost:18080/books/${editingBookId}`;

            const method = editingBookId === null
                ? "POST"
                : "PUT";

            const response = await fetch(
                url,
                {
                    method: method,
                    headers: {
                            "Content-Type": "application/json",
                        "Authorization": `Bearer ${sessionToken}`
                    },
                    body: JSON.stringify({
                        title: title,
                        author: author,
                        isbn: isbn,
                        category: category,
                        price: Number(price),
                        cost_price: Number(costPrice),
                        quantity: Number(quantity),
                        minimum_stock: Number(minimumStock)
                    })
                }
            );

            const data = await response.text();

            if (!response.ok) {

                console.error("Book operation failed:", data);

                addBookSuccessMessage.textContent = data;

                return;
            }

            addBookForm.reset();

            await loadBooks();

            resetAddBookModal();

            showToast(
                isEditing
                    ? "Book updated successfully."
                    : "Book added successfully.",
                "success"
            );

        } catch (error) {

            console.error(
                "Failed to process book:",
                error
            );
        }
    }
);

let books = []


async function loadBooks() {

    const booksMessage = document.getElementById("booksMessage");

    booksMessage.textContent = "Loading books...";

    try {

        const response = await fetch(
            "http://localhost:18080/books",
            {
                method: "GET",
                headers: {
                    "Authorization": `Bearer ${sessionToken}`
                }
            }
        );

        const data = await response.json();

        if (!response.ok) {
            booksMessage.textContent =
                "Failed to load books.";
            return;
        }

        books = data;

        displayBooks(books);

    } catch (error) {

        console.error("Failed to load books:", error);

        booksMessage.textContent =
            "Unable to connect to the server.";
    }
}

function resetAddBookModal() {
    addBookForm.reset();

    addBookModal.style.display = "none";
    showAddBookButton.style.display =
        role === "admin" || role === "storekeeper" ? "block" : "none";

    editingBookId = null;

    addBookModalTitle.textContent = "Add New Book";
    addBookSubmitButton.textContent = "Add Book";
    addBookSubmitButton.classList.remove("editing");

    addBookSuccessMessage.textContent = "";
}

function displayBooks(bookList) {

    const booksMessage = document.getElementById("booksMessage");
    const booksTableBody = document.getElementById("booksTableBody");

    booksTableBody.innerHTML = "";

    bookList.forEach(function (book) {

        const row = document.createElement("tr");

        row.innerHTML = `
        <td>${book.title}</td>
        <td>${book.author}</td>
        <td>${book.isbn || "-"}</td>
        <td>${book.category || "-"}</td>
        <td>₦${Number(book.price).toLocaleString()}</td>
        <td>₦${Number(book.cost_price).toLocaleString()}</td>
        <td>${book.quantity}</td>
        <td>
            ${
                role === "admin" || role === "storekeeper"
                ? `
                <button
                    class="action-button edit-book-button"
                    data-book-id="${book.book_id}"
                    title="Edit book"
                    aria-label="Edit book"
                >
                    <svg viewBox="0 0 24 24" aria-hidden="true">
                        <path d="M12 20h9"/>
                        <path d="M16.5 3.5a2.12 2.12 0 0 1 3 3L8 18l-4 1 1-4Z"/>
                    </svg>
                </button>

                <button
                    class="action-button restock-book-button"
                    data-book-id="${book.book_id}"
                    title="Restock book"
                    aria-label="Restock book"
                >
                    <svg viewBox="0 0 24 24" aria-hidden="true">
                        <path d="M20 7v5h-5"/>
                        <path d="M4 17v-5h5"/>
                        <path d="M5.6 9a7 7 0 0 1 12-2L20 12"/>
                        <path d="M18.4 15a7 7 0 0 1-12 2L4 12"/>
                    </svg>
                </button>

                <button
                    class="action-button delete-book-button"
                    data-book-id="${book.book_id}"
                    title="Delete book"
                    aria-label="Delete book"
                >
                    <svg viewBox="0 0 24 24" aria-hidden="true">
                        <path d="M3 6h18"/>
                        <path d="M8 6V4h8v2"/>
                        <path d="m19 6-1 14H6L5 6"/>
                        <path d="M10 11v5"/>
                        <path d="M14 11v5"/>
                    </svg>
                </button>
                `
                : "-"
            }
        </td>
        `;
        booksTableBody.appendChild(row);
    });

    booksMessage.textContent = `${bookList.length} book(s) found.`;

}

// Handle Edit, Restock and Delete actions
document.getElementById("booksTableBody").addEventListener(
    "click",
    function (event) {

        const editButton = event.target.closest(".edit-book-button");
        const restockButton = event.target.closest(".restock-book-button");
        const deleteButton = event.target.closest(".delete-book-button");

        // Ignore clicks that aren't on an action button
        if (!editButton && !restockButton && !deleteButton) {
            return;
        }

        const clickedButton = editButton || restockButton || deleteButton;
        const bookId = Number(clickedButton.dataset.bookId);

        const book = books.find(function (item) {
            return item.book_id === bookId;
        });

        if (!book) {
            return;
        }

        // EDIT BOOK
        if (editButton) {

            editingBookId = book.book_id;

            addBookModalTitle.textContent = "Edit Book";

            document.getElementById("bookTitle").value = book.title;
            document.getElementById("bookAuthor").value = book.author;
            document.getElementById("bookIsbn").value = book.isbn || "";
            document.getElementById("bookCategory").value = book.category || "";
            document.getElementById("bookPrice").value = book.price;
            document.getElementById("bookCostPrice").value = book.cost_price ?? "";
            document.getElementById("bookQuantity").value = book.quantity;
            document.getElementById("bookMinimumStock").value = book.minimum_stock;

            addBookSubmitButton.textContent = "Save Changes";
            addBookSubmitButton.classList.add("editing");

            addBookModal.style.display = "flex";
            showAddBookButton.style.display = "none";

            return;
        }

        // RESTOCK BOOK
        if (restockButton) {

            restockingBookId = book.book_id;

            restockBookTitle.textContent = book.title;
            restockCurrentQuantity.textContent = book.quantity;

            restockQuantity.value = "";
            restockMessage.textContent = "";

            restockBookModal.style.display = "flex";
            restockQuantity.focus();

            return;
        }

        // DELETE BOOK
        if (deleteButton) {

            deletingBookId = book.book_id;

            deleteBookMessage.textContent =
                `Are you sure you want to delete "${book.title}"?`;

            deleteBookModal.style.display = "flex";
        }
    }
);

// Cancel restocking
cancelRestock.addEventListener("click", function () {
    restockBookForm.reset();
    restockBookModal.style.display = "none";
    restockingBookId = null;
    restockMessage.textContent = "";
});

// Handle restocking
restockBookForm.addEventListener("submit", async function (event) {
    event.preventDefault();

    if (restockInProgress) return;

    const quantity = Number(restockQuantity.value);

    if (quantity <= 0) {
        restockMessage.textContent =
            "Quantity must be greater than zero.";
        return;
    }

    if (restockingBookId === null) {
        restockMessage.textContent = "No book selected.";
        return;
    }

    restockInProgress = true;
    restockSubmitButton.disabled = true;
    restockMessage.textContent = "Restocking...";

    try {
        const response = await fetch(
            `http://localhost:18080/books/${restockingBookId}/restock`,
            {
                method: "POST",
                headers: {
                    "Content-Type": "application/json",
                    "Authorization": `Bearer ${sessionToken}`
                },
                body: JSON.stringify({ quantity })
            }
        );

        const data = await response.text();

        if (!response.ok) {
            throw new Error(data || "Failed to restock book.");
        }

        await loadBooks();

        restockBookForm.reset();
        restockBookModal.style.display = "none";
        restockingBookId = null;
        restockMessage.textContent = "";

        showToast("Book restocked successfully.", "success");

    } catch (error) {
        console.error("Failed to restock book:", error);
        restockMessage.textContent =
            error.message || "Unable to connect to the server.";

    } finally {
        restockInProgress = false;
        restockSubmitButton.disabled = false;
    }
});

// Cancel deletion
cancelDeleteBook.addEventListener("click", function () {
    deleteBookModal.style.display = "none";
    deletingBookId = null;
});

confirmDeleteBook.addEventListener("click", async function () {

    if (deletingBookId === null) {
        return;
    }

    confirmDeleteBook.disabled = true;
    confirmDeleteBook.textContent = "Deleting...";

    try {

        const response = await fetch(
            `http://localhost:18080/books/${deletingBookId}`,
            {
                method: "DELETE",
                headers: {
                    "Authorization": `Bearer ${sessionToken}`
                }
            }
        );

        const data = await response.text();

        if (!response.ok) {
            throw new Error(data || "Failed to delete book.");
        }

        deleteBookModal.style.display = "none";
        deletingBookId = null;

        await loadBooks();

        showToast("Book deleted successfully.", "success");

    } catch (error) {

        console.error("Failed to delete book:", error);

        deleteBookMessage.textContent = error.message;

    } finally {

        confirmDeleteBook.disabled = false;
        confirmDeleteBook.textContent = "Delete";

    }
});


document.getElementById("bookSearch").addEventListener(
    "input",
    function () {

        const searchTerm = this.value.trim().toLowerCase();

        const filteredBooks = books.filter(function (book) {

            return (
                book.title.toLowerCase().includes(searchTerm) ||
                book.author.toLowerCase().includes(searchTerm) ||
                (book.isbn && book.isbn.includes(searchTerm))
            );
        });

        displayBooks(filteredBooks);
    }
);

loadBooks();