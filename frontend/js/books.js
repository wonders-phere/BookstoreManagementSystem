const sessionToken = localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

setupNavigation();


async function loadBooks() {

    const booksMessage = document.getElementById("booksMessage");
    const booksTableBody = document.getElementById("booksTableBody");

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

        const books = await response.json();

        if (!response.ok) {
            booksMessage.textContent =
                "Failed to load books.";
            return;
        }

        booksTableBody.innerHTML = "";

        books.forEach(function (book) {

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
            `${books.length} book(s) found.`;

    } catch (error) {

        console.error("Failed to load books:", error);

        booksMessage.textContent =
            "Unable to connect to the server.";
    }
}


document.getElementById("logoutButton").addEventListener(
    "click",
    function () {
        localStorage.clear();
        window.location.href = "index.html";
    }
);


loadBooks();