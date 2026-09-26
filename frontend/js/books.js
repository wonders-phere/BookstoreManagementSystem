const sessionToken = localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

setupNavigation();

let books = [];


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
            <td>${book.quantity}</td>
        `;

        booksTableBody.appendChild(row);
    });

    booksMessage.textContent =
        `${bookList.length} book(s) found.`;
}


document.getElementById("bookSearch").addEventListener(
    "input",
    function () {

        const searchTerm =
            this.value.trim().toLowerCase();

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