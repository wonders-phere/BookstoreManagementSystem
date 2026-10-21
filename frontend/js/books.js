const sessionToken = localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

setupNavigation();
const role = localStorage.getItem("userRole");
let editingBookId = null;
let restockingBookId = null;
let restockInProgress = false;

const showAddBookButton =
    document.getElementById("showAddBookButton");

const addBookForm =
    document.getElementById("addBookForm");

const cancelAddBook =
    document.getElementById("cancelAddBook");

const addBookMessage =
    document.getElementById("addBookMessage");

const restockBookModal =
    document.getElementById("restockBookModal");

const restockBookForm =
    document.getElementById("restockBookForm");

const cancelRestock =
    document.getElementById("cancelRestock");

const restockBookTitle =
    document.getElementById("restockBookTitle");

const restockCurrentQuantity =
    document.getElementById("restockCurrentQuantity");

const restockQuantity =
    document.getElementById("restockQuantity");

const restockMessage =
    document.getElementById("restockMessage");

const restockSubmitButton =
    restockBookForm.querySelector(
        "button[type='submit']"
    );


if (role === "admin" || role === "storekeeper") {

    showAddBookButton.style.display = "block";

} else {

    showAddBookButton.style.display = "none";
}

showAddBookButton.addEventListener(
    "click",
    function () {

        addBookModal.style.display = "flex";

        showAddBookButton.style.display = "none";
    }
);


cancelAddBook.addEventListener(
    "click",
    function () {

        addBookForm.reset();

        addBookModal.style.display = "none";
        showAddBookButton.style.display = "block";

        editingBookId = null;

        document.querySelector(
            "#addBookModal h2"
        ).textContent = "Add New Book";

        document.querySelector(
            "#addBookForm button[type='submit']"
        ).textContent = "Add Book";

        addBookSuccessMessage.textContent = "";
    }
);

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

        const addBookSuccessMessage = document.getElementById("addBookSuccessMessage");

        console.log({
            title,
            author,
            isbn,
            category,
            price,
            costPrice,
            quantity,
            minimumStock
        });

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

            addBookSuccessMessage.textContent = data;

            addBookForm.reset();

            await loadBooks();

            setTimeout(function () {

                addBookModal.style.display = "none";
                showAddBookButton.style.display = "block";

                editingBookId = null;

                document.querySelector(
                    "#addBookModal h2"
                ).textContent = "Add New Book";

                document.querySelector(
                    "#addBookForm button[type='submit']"
                ).textContent = "Add Book";

                addBookSuccessMessage.textContent = "";

            }, 1000);

            console.log(
                "Book operation successful:",
            data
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
                    class="edit-book-button"
                    data-book-id="${book.book_id}"
                >
                    Edit
                </button>

                <button
                    class="restock-book-button"
                    data-book-id="${book.book_id}"
                >
                    Restock
                </button>

                <button
                    class="delete-book-button"
                    data-book-id="${book.book_id}"
                >
                    Delete
                </button>                `
                : "-"
            }
        </td>
        `;
        booksTableBody.appendChild(row);
    });

    booksMessage.textContent = `${bookList.length} book(s) found.`;

    document.querySelectorAll(".edit-book-button").forEach(
        function (button) {
            button.addEventListener("click", function () {
                const bookId = Number(button.dataset.bookId);

                const book = bookList.find(function (item) {
                    return item.book_id === bookId;
                });

                if (!book) {
                    return;
                }

                editingBookId = book.book_id;

                document.querySelector("#addBookModal h2").textContent = "Edit Book";

                document.getElementById("bookTitle").value = book.title;

                document.getElementById("bookAuthor").value = book.author;

                document.getElementById("bookIsbn").value = book.isbn || "";

                document.getElementById("bookCategory").value = book.category || "";

                document.getElementById("bookPrice").value = book.price;

                document.getElementById("bookCostPrice").value = book.cost_price ?? "";

                document.getElementById("bookQuantity").value = book.quantity;

                document.getElementById("bookMinimumStock").value = book.minimum_stock;

                document.querySelector(
                    "#addBookForm button[type='submit']"
                ).textContent = "Save Changes";

                addBookModal.style.display = "flex";
                showAddBookButton.style.display = "none";
            });
        }
    );

    document.querySelectorAll(".restock-book-button").forEach(
        function (button) {
            button.addEventListener(
                "click",
                function () {

                    const bookId = Number(button.dataset.bookId);

                    const book = bookList.find(function (item) {
                        return item.book_id === bookId;
                    });

                    if (!book) {
                        return;
                    }

                    restockingBookId = book.book_id;

                    restockBookTitle.textContent = book.title;

                    restockCurrentQuantity.textContent = book.quantity;

                    restockQuantity.value = "";

                    restockMessage.textContent = "";

                    restockBookModal.style.display = "flex";

                    restockQuantity.focus();
                }
            );
        }
    );

    cancelRestock.addEventListener(
        "click",
        function () {
            restockBookForm.reset();
            restockBookModal.style.display = "none";
            restockingBookId = null;
            restockMessage.textContent = "";
        }
    );

    restockBookForm.addEventListener(
        "submit",
        async function (event) {
            event.preventDefault();
            if (restockInProgress) {
                return;
            }

            restockInProgress = true;
            restockSubmitButton.disabled = true;

            const quantity = Number(restockQuantity.value);
            if (quantity <= 0) {
                restockMessage.textContent = "Quantity must be greater than zero.";
                return;
            }

            if (restockingBookId === null) {
                restockMessage.textContent = "No book selected.";
                return;
            }

            restockMessage.textContent = "Restocking...";
            try {
                const response = await fetch(
                    `http://localhost:18080/books/${restockingBookId}/restock`,
                {
                    method: "POST",
                    headers: {
                        "Content-Type": "application/json",
                        "Authorization":
                            `Bearer ${sessionToken}`
                    },
                    body: JSON.stringify({
                        quantity: quantity
                    })
                }
            );

            const data = await response.text();

            if (!response.ok) {
                restockMessage.textContent = data;
                restockInProgress = false;
                restockSubmitButton.disabled = false;
                return;
            }

            restockMessage.textContent = data;

            await loadBooks();

            setTimeout(function () {

                restockBookForm.reset();
                restockBookModal.style.display = "none";
                restockingBookId = null;
                restockMessage.textContent = "";
                restockInProgress = false;
                restockSubmitButton.disabled = false;

            }, 1000);

            } catch (error) {
                console.error(
                    "Failed to restock book:",
                    error
                );

                restockInProgress = false;
                restockSubmitButton.disabled = false;
                restockMessage.textContent = "Unable to connect to the server.";
            }
        }
    );

    document.querySelectorAll(".delete-book-button").forEach(
        function (button) {

            button.addEventListener(
                "click",
                async function () {

                    const bookId =
                        Number(button.dataset.bookId);

                    const confirmed =
                        confirm(
                            "Are you sure you want to delete this book?"
                        );

                    if (!confirmed) {
                        return;
                    }

                    try {

                        const response = await fetch(
                            `http://localhost:18080/books/${bookId}`,
                            {
                                method: "DELETE",
                                headers: {
                                    "Authorization":
                                        `Bearer ${sessionToken}`
                                }
                            }
                        );

                    const data =
                        await response.text();

                    if (!response.ok) {

                        console.error(
                            "Failed to delete book:",
                            data
                        );

                        alert(data);

                        return;
                    }

                    await loadBooks();

                    } catch (error) {

                        console.error(
                            "Failed to delete book:",
                        error
                        );

                        alert(
                            "Unable to connect to the server."
                        );
                    }
                }
            );
        }
    );
}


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


document.getElementById("logoutButton").addEventListener(
    "click",
    function () {
        localStorage.clear();
        window.location.href = "index.html";
    }
);


loadBooks();