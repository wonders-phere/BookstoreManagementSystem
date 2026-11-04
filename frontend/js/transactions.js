const API_URL = "http://localhost:18080";

const sessionToken = localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

let books = [];
let cart = [];
let currentPage = 1;
let booksPerPage = 6;


document.addEventListener("DOMContentLoaded", () => {

    setupNavigation();
    loadBooks();

    document
        .getElementById("bookSearch")
        .addEventListener("input", () => {
            currentPage = 1;
            displayBooks();
        });

    document
        .getElementById("completeSaleButton")
        .addEventListener("click", openSaleConfirmation);

    document
        .getElementById("cancelSaleButton")
        .addEventListener("click", () => {
            document.getElementById("saleConfirmationDialog").close();
        });

    document
        .getElementById("confirmSaleButton")
        .addEventListener("click", completeSale);

    // Book event delegation
    document
        .getElementById("booksContainer")
        .addEventListener("click", event => {
            const button = event.target.closest(".add-to-cart-button");

            if (!button) return;

            const bookId = Number(button.dataset.bookId);
            addToCart(bookId);
        });
        
    // Cart event delegation
    document
        .getElementById("cartContainer")
        .addEventListener("click", event => {
            const button = event.target.closest("button");

            if (!button) return;

            const bookId = Number(button.dataset.bookId);

            if (button.classList.contains("increase-quantity")) {
                increaseQuantity(bookId);
            } else if (button.classList.contains("decrease-quantity")) {
                decreaseQuantity(bookId);
            } else if (button.classList.contains("remove-item")) {
                removeFromCart(bookId);
            }
        });

    // Window resize
    window.addEventListener("resize", () => {
        currentPage = 1;
        displayBooks();
    });

    displayCart();
});

async function loadBooks() {
    try {

        const response = await fetch(
            `${API_URL}/books`,
            {
                headers: {
                    "Authorization": `Bearer ${sessionToken}`
                }
            }
        );

        if (!response.ok) {
            throw new Error("Failed to load books");
        }

        books = await response.json();

        displayBooks();

    } catch (error) {

        console.error(error);

        document.getElementById("booksContainer").innerHTML =
            "<p>Failed to load books.</p>";
    }
}

function getBooksPerPage() {
    const container = document.getElementById("booksContainer");
    const styles = window.getComputedStyle(container);

    const columns = styles.gridTemplateColumns
        .split(" ")
        .filter(column => column.trim() !== "").length;

    return columns * 2;
}

function displayBooks() {
    const container = document.getElementById("booksContainer");
    const resultsCount = document.getElementById("resultsCount");
    const pagination = document.getElementById("pagination");

    booksPerPage = getBooksPerPage();

    const searchTerm = document
        .getElementById("bookSearch")
        .value
        .toLowerCase()
        .trim();

    let filteredBooks = books;

    if (searchTerm !== "") {
        filteredBooks = books
            .filter(book => {
                const title = (book.title || "").toLowerCase();
                const author = (book.author || "").toLowerCase();
                const isbn = (book.isbn || "").toLowerCase();
                const category = (book.category || "").toLowerCase();

                return (
                    title.includes(searchTerm) ||
                    author.includes(searchTerm) ||
                    isbn.includes(searchTerm) ||
                    category.includes(searchTerm)
                );
            })
            .sort((a, b) => {
                const getMatchRank = book => {
                    const title = (book.title || "").toLowerCase();
                    const author = (book.author || "").toLowerCase();
                    const isbn = (book.isbn || "").toLowerCase();
                    const category = (book.category || "").toLowerCase();

                    if (title === searchTerm) return 1;
                    if (title.startsWith(searchTerm)) return 2;
                    if (title.includes(searchTerm)) return 3;
                    if (author.includes(searchTerm)) return 4;
                    if (isbn.includes(searchTerm)) return 5;
                    if (category.includes(searchTerm)) return 6;

                    return 7;
                };

                const rankDifference =
                    getMatchRank(a) - getMatchRank(b);

                return rankDifference !== 0
                    ? rankDifference
                    : a.title.localeCompare(b.title);
            });
    }

    const totalBooks = filteredBooks.length;
    const totalPages = Math.ceil(totalBooks / booksPerPage);

    if (currentPage > totalPages) {
        currentPage = Math.max(1, totalPages);
    }

    resultsCount.textContent =
        `Showing ${totalBooks === 0 ? 0 : (currentPage - 1) * booksPerPage + 1} – ${Math.min(currentPage * booksPerPage, totalBooks)} of ${totalBooks} books`;

    if (totalBooks === 0) {
        container.innerHTML = "<p>No books found.</p>";
        pagination.innerHTML = "";
        return;
    }

    const startIndex = (currentPage - 1) * booksPerPage;
    const visibleBooks = filteredBooks.slice(
        startIndex,
        startIndex + booksPerPage
    );

    container.innerHTML = visibleBooks.map(book => `
        <div class="book-card">
            <h3>${book.title}</h3>
            <p>Author: ${book.author}</p>
            <p>Price: ₦${Number(book.price).toLocaleString()}</p>
            <p>
                ${book.quantity <= 0
                ? '<strong class="out-of-stock">Out of Stock</strong>'
                : book.quantity <= book.minimum_stock
                    ? `<span class="low-stock">Low Stock (${book.quantity})</span>`
                    : `Stock: ${book.quantity}`}
            </p>
            <div class="book-tooltip">
                <p>Category: ${book.category || "N/A"}</p>
                <p>Minimum stock: ${book.minimum_stock ?? "N/A"}</p>
            </div>
            <button
                class="add-to-cart-button"
                data-book-id="${book.book_id}"
                ${book.quantity <= 0 ? "disabled" : ""}
            >
                Add to Sale
            </button>
        </div>
    `).join("");
    setupBookTooltips();

    if (totalPages <= 1) {
        pagination.innerHTML = "";
        return;
    }

    pagination.innerHTML = `
        <button id="previousPage" ${currentPage === 1 ? "disabled" : ""}>
            Previous
        </button>
        <span>Page ${currentPage} of ${totalPages}</span>
        <button id="nextPage" ${currentPage === totalPages ? "disabled" : ""}>
            Next
        </button>
    `;

    document.getElementById("previousPage")
        .addEventListener("click", () => {
            currentPage--;
            displayBooks();
        });

    document.getElementById("nextPage")
        .addEventListener("click", () => {
            currentPage++;
            displayBooks();
        });

    //setupBookTooltips();
}


function setupBookTooltips() {
    document.querySelectorAll(".book-card").forEach(card => {
        const tooltip = card.querySelector(".book-tooltip");
        let hoverTimer;

        card.addEventListener("mouseenter", () => {
            hoverTimer = setTimeout(() => {
                card.classList.add("show-tooltip");
            }, 600);
        });

        card.addEventListener("mousemove", event => {
            const offset = 14;
            const tooltipWidth = tooltip.offsetWidth;
            const tooltipHeight = tooltip.offsetHeight;

            let left = event.clientX + offset;
            let top = event.clientY + offset;

            if (left + tooltipWidth > window.innerWidth) {
                left = event.clientX - tooltipWidth - offset;
            }

            if (top + tooltipHeight > window.innerHeight) {
                top = event.clientY - tooltipHeight - offset;
            }

            tooltip.style.left = `${left}px`;
            tooltip.style.top = `${top}px`;
        });

        card.addEventListener("mouseleave", () => {
            clearTimeout(hoverTimer);
            card.classList.remove("show-tooltip");
        });
    });
}


function addToCart(bookId) {

    const book = books.find(
        book => book.book_id === bookId
    );

    if (!book) {
        return;
    }

    const existingItem = cart.find(
        item => item.book_id === bookId
    );

    if (existingItem) {

        if (existingItem.quantity >= existingItem.available_quantity) {
            showToast("Cannot add more than the available stock.", "error");
            return;
        }

        existingItem.quantity++;

    } else {

        cart.push({
            book_id: book.book_id,
            title: book.title,
            price: Number(book.price),
            quantity: 1,
            available_quantity: book.quantity
        });
    }

    displayCart();
}



function displayCart() {
    const container = document.getElementById("cartContainer");

    if (cart.length === 0) {
        container.innerHTML = "<p>No items added to the sale.</p>";
        updateTotal();
        return;
    }

    const rows = cart.map(item => {
        const subtotal = item.price * item.quantity;

        return `
            <tr>
                <td>${item.title}</td>

                <td>₦${item.price.toLocaleString()}</td>

                <td>
                    <div class="quantity-controls">
                        <button
                            class="decrease-quantity"
                            data-book-id="${item.book_id}"
                            aria-label="Decrease ${item.title} quantity"
                        >−</button>

                        <span>${item.quantity}</span>

                        <button
                            class="increase-quantity"
                            data-book-id="${item.book_id}"
                            aria-label="Increase ${item.title} quantity"
                        >+</button>
                    </div>
                </td>

                <td>₦${subtotal.toLocaleString()}</td>

                <td>
                        <button
                            class="remove-item"
                            data-book-id="${item.book_id}"
                        >Remove</button>
                </td>
            </tr>
        `;
    }).join("");

    container.innerHTML = `
        <div class="cart-table-wrapper">
            <table class="cart-table">
                <thead>
                    <tr>
                        <th>Book</th>
                        <th>Unit Price</th>
                        <th>Quantity</th>
                        <th>Subtotal</th>
                        <th>Action</th>
                    </tr>
                </thead>

                <tbody>
                    ${rows}
                </tbody>
            </table>
        </div>
    `;

    updateTotal();
}

function increaseQuantity(bookId) {

    const item = cart.find(
        item => item.book_id === bookId
    );

    if (!item) {
        return;
    }

    if (item.quantity >= item.available_quantity) {
        showToast("Cannot exceed available stock.", "error");
        return;
    }

    item.quantity++;

    displayCart();
}


function decreaseQuantity(bookId) {

    const item = cart.find(
        item => item.book_id === bookId
    );

    if (!item) {
        return;
    }

    item.quantity--;

    if (item.quantity <= 0) {
        removeFromCart(bookId);
        return;
    }

    displayCart();
}


function removeFromCart(bookId) {

    cart = cart.filter(
        item => item.book_id !== bookId
    );

    displayCart();
}


function updateTotal() {

    const total = cart.reduce(
        (sum, item) =>
            sum + (item.price * item.quantity),
        0
    );

    document.getElementById("saleTotal").textContent =
        `Total: ₦${total.toLocaleString()}`;
}

function openSaleConfirmation() {
    const dialog = document.getElementById("saleConfirmationDialog");
    const itemsContainer = document.getElementById("confirmationItems");
    const totalElement = document.getElementById("confirmationTotal");
    const message = document.getElementById("confirmationMessage");

    if (cart.length === 0) {
        showToast("Add at least one book before completing the sale.", "error");
        return;
    }

    
    itemsContainer.innerHTML = `
        <table class="confirmation-table">
            <thead>
                <tr>
                    <th>Title</th>
                    <th>Quantity</th>
                </tr>
            </thead>
            <tbody>
                ${cart.map(item => `
                    <tr>
                        <td>${item.title}</td>
                        <td>${item.quantity}</td>
                    </tr>
                `).join("")}
            </tbody>
        </table>
    `;


    const total = cart.reduce(
        (sum, item) => sum + item.price * item.quantity,
        0
    );

    totalElement.textContent =
        `Total: ₦${total.toLocaleString()}`;

    message.textContent = "";

    dialog.showModal();
}

async function completeSale() {

    const message = document.getElementById("saleMessage");

    const button = document.getElementById("completeSaleButton");
    const confirmButton = document.getElementById("confirmSaleButton");

    if (confirmButton.disabled) {
        return;
    }

    confirmButton.disabled = true;

    button.disabled = true;
    message.textContent = "Processing sale...";

    try {

        const response = await fetch(
            `${API_URL}/transactions`,
            {
                method: "POST",
                headers: {
                    "Content-Type": "application/json",
                    "Authorization": `Bearer ${sessionToken}`
                },
                body: JSON.stringify({
                    items: cart.map(item => ({
                        book_id: item.book_id,
                        quantity: item.quantity
                    }))
                })
            }
        );

        const responseText = await response.text();

        let result = {};

        try {
            result = JSON.parse(responseText);
        } catch {
            result = { message: responseText };
        }

        if (!response.ok) {
            throw new Error(
                result.message || result.error ||
                "The sale could not be completed."
            );
        }

        cart = [];
        displayCart();
        document.getElementById("saleConfirmationDialog").close();

        await loadBooks();

        saleMessage.textContent = "";

        showToast("Sale completed successfully.", "success");

    } catch (error) {
        saleMessage.textContent = "";
        showToast(error.message, "error");
    
    } finally {
        button.disabled = false;
        confirmButton.disabled = false;
    }
}