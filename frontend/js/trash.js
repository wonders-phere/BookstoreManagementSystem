const sessionToken =
    localStorage.getItem("sessionToken");

if (!sessionToken) {
    window.location.href = "index.html";
}

setupNavigation();

const role =
    localStorage.getItem("userRole");

const trashMessage =
    document.getElementById("trashMessage");

const trashTableBody =
    document.getElementById("trashTableBody");

async function loadTrash() {

    trashMessage.textContent =
        "Loading deleted books...";

    try {

        const response = await fetch(
            "http://localhost:18080/trash",
            {
                method: "GET",
                headers: {
                    "Authorization":
                        `Bearer ${sessionToken}`
                }
            }
        );

        const data =
            await response.json();

        if (!response.ok) {

            trashMessage.textContent =
                "Failed to load Trash.";

            return;
        }

        displayTrash(data);

    } catch (error) {

        console.error(
            "Failed to load Trash:",
            error
        );

        trashMessage.textContent =
            "Unable to connect to the server.";
    }
}

function displayTrash(bookList) {

    trashTableBody.innerHTML = "";

    bookList.forEach(function (book) {

        const row =
            document.createElement("tr");

        row.innerHTML = `
            <td>${book.title}</td>
            <td>${book.author}</td>
            <td>${book.isbn || "-"}</td>
            <td>${book.category || "-"}</td>
            <td>₦${Number(book.price).toLocaleString()}</td>
            <td>${book.quantity}</td>
            <td>
                <button
                    class="restore-book-button"
                    data-book-id="${book.book_id}"
                >
                    Restore
                </button>

                ${
                    role === "admin"
                    ? `
                    <button
                        class="permanent-delete-button"
                        data-book-id="${book.book_id}"
                    >
                        Delete
                    </button>
                    `
                    : ""
                }
            </td>
        `;

        trashTableBody.appendChild(row);
    });

    trashMessage.textContent =
        `${bookList.length} deleted book(s) found.`;

    document.querySelectorAll(".restore-book-button").forEach(
        function (button) {

            button.addEventListener(
                "click",
                async function () {

                    const bookId =
                        Number(button.dataset.bookId);

                    const confirmed =
                        confirm(
                            "Are you sure you want to restore this book?"
                        );

                    if (!confirmed) {
                        return;
                    }

                    try {

                        const response = await fetch(
                            `http://localhost:18080/books/${bookId}/restore`,
                            {
                                method: "POST",
                                headers: {
                                    "Authorization":
                                        `Bearer ${sessionToken}`
                                }
                            }
                        );

                        const data =
                            await response.text();

                        if (!response.ok) {

                            alert(data);

                            return;
                        }

                        await loadTrash();

                        } catch (error) {

                        console.error(
                            "Failed to restore book:",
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

    document.querySelectorAll(".permanent-delete-button").forEach(
        function (button) {

            button.addEventListener(
                "click",
                async function () {

                    const bookId =
                        Number(button.dataset.bookId);

                    const confirmed =
                        confirm(
                            "This will permanently delete the book. This action cannot be undone. Continue?"
                        );

                    if (!confirmed) {
                        return;
                    }

                    try {

                        const response = await fetch(
                            `http://localhost:18080/trash/${bookId}`,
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

                            alert(data);

                            return;
                        }

                        await loadTrash();

                        } catch (error) {

                        console.error(
                            "Failed to permanently delete book:",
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

loadTrash();