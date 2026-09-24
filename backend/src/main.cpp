#include <iostream>
#include <mysql/mysql.h>
#include "crow.h"
#include <string>
#include <cstdlib>

int main()
{
    // 1. Initialize MySQL
    MYSQL* connection = mysql_init(nullptr);

    if (!connection)
    {
        std::cerr << "MySQL Initialization failed!" << std::endl;
        return 1;
    }

    // Enable cleartext password plugin
    bool enable_cleartext = true;
    mysql_options(connection, MYSQL_ENABLE_CLEARTEXT_PLUGIN, &enable_cleartext);

    // Get database password from environment variable
    const char* db_password = std::getenv("BOOKSTORE_DB_PASSWORD");

    if (!db_password)
    {
        std::cerr << "BOOKSTORE_DB_PASSWORD environment variable is not set!\n";
        mysql_close(connection);
        return 1;
    }

    // 2. Connect to bookstore database
    if (!mysql_real_connect(
            connection,
            "127.0.0.1",
            "root",
            db_password,
            "bookstore_management",
            3306,
            nullptr,
            0))
    {
        std::cerr << "Database Connection Failed: "
                  << mysql_error(connection) << std::endl;

        mysql_close(connection);
        return 1;
    }

    std::cout << "MySQL Database Connection Verified Successfully!"
              << std::endl;

    // 3. Start Crow
    crow::SimpleApp app;

    // Root endpoint
    CROW_ROUTE(app, "/")([]()
    {
        return "Bookstore Management System Backend is running.";
    });

    // Books endpoint
    CROW_ROUTE(app, "/books")([&connection]()
    {
        if (mysql_query(
                connection,
                "SELECT book_id, title, author, isbn, category, price, quantity, minimum_stock FROM books") != 0)
        {
            return crow::response(500, "Failed to retrieve books");
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(500, "Failed to retrieve query result");
        }

        crow::json::wvalue books;

int index = 0;

MYSQL_ROW row;

while ((row = mysql_fetch_row(result)) != nullptr)
{
    books[index]["book_id"] = std::stoi(row[0]);
    books[index]["title"] = row[1];
    books[index]["author"] = row[2];
    books[index]["isbn"] = row[3];
    books[index]["category"] = row[4];
    books[index]["price"] = std::stod(row[5]);
    books[index]["quantity"] = std::stoi(row[6]);
    books[index]["minimum_stock"] = std::stoi(row[7]);

    index++;
}

        mysql_free_result(result);

        return crow::response(books);
    });

    CROW_ROUTE(app, "/books").methods(crow::HTTPMethod::POST)
    ([&connection](const crow::request& req)
    {
    auto body = crow::json::load(req.body);

    if (!body)
    {
        return crow::response(400, "Invalid JSON");
    }

    std::string title = body["title"].s();
    std::string author = body["author"].s();
    std::string isbn = body["isbn"].s();
    std::string category = body["category"].s();

    double price = body["price"].d();
    int quantity = body["quantity"].i();
    int minimum_stock = body["minimum_stock"].i();

    std::string query =
    "INSERT INTO books "
    "(title, author, isbn, category, price, quantity, minimum_stock) "
    "VALUES ('" + title + "', '" + author + "', '" + isbn + "', '" +
    category + "', " + std::to_string(price) + ", " +
    std::to_string(quantity) + ", " +
    std::to_string(minimum_stock) + ")";

    if (mysql_query(connection, query.c_str()) != 0)
    {
    return crow::response(500, "Failed to add book");
    }

    return crow::response(201, "Book added successfully");
    });

    CROW_ROUTE(app, "/books/<int>").methods(crow::HTTPMethod::PUT)
    ([&connection](const crow::request& req, int book_id)
    {
    auto body = crow::json::load(req.body);

    if (!body)
    {
        return crow::response(400, "Invalid JSON");
    }

    std::string title = body["title"].s();
    std::string author = body["author"].s();
    std::string isbn = body["isbn"].s();
    std::string category = body["category"].s();

    double price = body["price"].d();
    int quantity = body["quantity"].i();
    int minimum_stock = body["minimum_stock"].i();

    std::string query =
    "UPDATE books SET "
    "title = '" + title + "', "
    "author = '" + author + "', "
    "isbn = '" + isbn + "', "
    "category = '" + category + "', "
    "price = " + std::to_string(price) + ", "
    "quantity = " + std::to_string(quantity) + ", "
    "minimum_stock = " + std::to_string(minimum_stock) +
    " WHERE book_id = " + std::to_string(book_id);

    if (mysql_query(connection, query.c_str()) != 0)
    {
    return crow::response(500, "Failed to update book");
    }

    if (mysql_affected_rows(connection) == 0)
    {
    return crow::response(404, "Book not found");
    }

    return crow::response(200, "Book updated successfully");
    });

    CROW_ROUTE(app, "/books/<int>").methods(crow::HTTPMethod::Delete)
    ([&connection](int book_id)
    {
    std::string query =
        "DELETE FROM books WHERE book_id = " +
        std::to_string(book_id);

    if (mysql_query(connection, query.c_str()) != 0)
    {
        return crow::response(500, "Failed to delete book");
    }

    if (mysql_affected_rows(connection) == 0)
    {
        return crow::response(404, "Book not found");
    }

    return crow::response(200, "Book deleted successfully");
    });
    
    CROW_ROUTE(app, "/books/<int>/restock").methods(crow::HTTPMethod::POST)
    ([&connection](const crow::request& req, int book_id)
    {
    auto body = crow::json::load(req.body);

    if (!body)
    {
        return crow::response(400, "Invalid JSON");
    }

    int restock_quantity = body["quantity"].i();

    if (restock_quantity <= 0)
    {
        return crow::response(400, "Restock quantity must be greater than zero");
    }

    std::string query =
    "UPDATE books SET quantity = quantity + " +
    std::to_string(restock_quantity) +
    " WHERE book_id = " + std::to_string(book_id);

    if (mysql_query(connection, query.c_str()) != 0)
    {
    return crow::response(500, "Failed to restock book");
    }

    if (mysql_affected_rows(connection) == 0)
    {
    return crow::response(404, "Book not found");
    }

    return crow::response(200, "Book restocked successfully");
    });

    // End-of-day setting
    CROW_ROUTE(app, "/settings/end-of-day")
    ([&connection]()
    {
    if (mysql_query(
            connection,
            "SELECT setting_value FROM settings WHERE setting_name = 'end_of_day_time'") != 0)
    {
        return crow::response(500, "Failed to retrieve end-of-day time");
    }

    MYSQL_RES* result = mysql_store_result(connection);

    if (result == nullptr)
    {
        return crow::response(500, "Failed to retrieve setting");
    }

    MYSQL_ROW row = mysql_fetch_row(result);

    if (row == nullptr)
    {
        mysql_free_result(result);
        return crow::response(404, "End-of-day time not found");
    }

    std::string end_of_day_time = row[0];

    mysql_free_result(result);

    crow::json::wvalue response;
    response["end_of_day_time"] = end_of_day_time;

    return crow::response(response);
    });

    // Update end-of-day setting
    CROW_ROUTE(app, "/settings/end-of-day").methods(crow::HTTPMethod::PUT)
    ([&connection](const crow::request& req)
    {
    auto body = crow::json::load(req.body);

    if (!body)
    {
        return crow::response(400, "Invalid JSON");
    }

    std::string time = body["time"].s();

    std::string query =
        "UPDATE settings SET setting_value = '" +
        time +
        "' WHERE setting_name = 'end_of_day_time'";

    if (mysql_query(connection, query.c_str()) != 0)
    {
        return crow::response(500, "Failed to update end-of-day time");
    }

    if (mysql_affected_rows(connection) == 0)
    {
        return crow::response(404, "End-of-day setting not found");
    }

    return crow::response(200, "End-of-day time updated successfully");
    });

    // Low-stock check
    CROW_ROUTE(app, "/stock-check")
    ([&connection]()
    {
    if (mysql_query(
            connection,
            "SELECT book_id, title, quantity, minimum_stock "
            "FROM books WHERE quantity <= minimum_stock") != 0)
    {
        return crow::response(500, "Failed to check stock");
    }

    MYSQL_RES* result = mysql_store_result(connection);

    if (result == nullptr)
    {
        return crow::response(500, "Failed to retrieve stock data");
    }

    crow::json::wvalue low_stock_books;

    int index = 0;

    MYSQL_ROW row;

    while ((row = mysql_fetch_row(result)) != nullptr)
    {
        low_stock_books[index]["book_id"] = std::stoi(row[0]);
        low_stock_books[index]["title"] = row[1];
        low_stock_books[index]["quantity"] = std::stoi(row[2]);
        low_stock_books[index]["minimum_stock"] = std::stoi(row[3]);

        index++;
    }

    mysql_free_result(result);

    return crow::response(low_stock_books);
    });

    // Sales / Transactions
    CROW_ROUTE(app, "/transactions").methods(crow::HTTPMethod::POST)
    ([&connection](const crow::request& req)
    {
    auto body = crow::json::load(req.body);

    if (!body)
    {
        return crow::response(400, "Invalid JSON");
    }

    int user_id = body["user_id"].i();
    auto items = body["items"];

    // process the sale items
    double total_amount = 0.0;

    for (const auto& item : items)
    {
    int book_id = item["book_id"].i();
    int quantity = item["quantity"].i();

    if (quantity <= 0)
    {
        return crow::response(400, "Quantity must be greater than zero");
    }

    std::string query =
        "SELECT price, quantity FROM books WHERE book_id = " +
        std::to_string(book_id);

    if (mysql_query(connection, query.c_str()) != 0)
    {
        return crow::response(500, "Failed to check book");
    }

    MYSQL_RES* result = mysql_store_result(connection);

    if (result == nullptr)
    {
        return crow::response(500, "Failed to retrieve book");
    }

    MYSQL_ROW row = mysql_fetch_row(result);

    if (row == nullptr)
    {
        mysql_free_result(result);
        return crow::response(404, "Book not found");
    }

    double price = std::stod(row[0]);
    int available_quantity = std::stoi(row[1]);

    mysql_free_result(result);

    if (quantity > available_quantity)
    {
        return crow::response(400, "Insufficient stock");
    }

    total_amount += price * quantity;
    }

    std::string transaction_query =
    "INSERT INTO transactions (user_id, total_amount) VALUES (" +
    std::to_string(user_id) + ", " +
    std::to_string(total_amount) + ")";

    if (mysql_query(connection, transaction_query.c_str()) != 0)
    {
    return crow::response(500, "Failed to create transaction");
    }

    unsigned long long transaction_id = mysql_insert_id(connection);

    for (const auto& item : items)
    {
    int book_id = item["book_id"].i();
    int quantity = item["quantity"].i();

    // Get the current price
    std::string price_query =
        "SELECT price FROM books WHERE book_id = " +
        std::to_string(book_id);

   if (mysql_query(connection, price_query.c_str()) != 0)   
    {
    return crow::response(500, "Failed to retrieve book price");
    }

    MYSQL_RES* result = mysql_store_result(connection);

    if (result == nullptr)
    {
    return crow::response(500, "Failed to retrieve book price");
    }

    MYSQL_ROW row = mysql_fetch_row(result);

    if (row == nullptr)
    {
    mysql_free_result(result);
    return crow::response(404, "Book not found");
    }

    double price = std::stod(row[0]);

    mysql_free_result(result);

    // Record the item in the transaction
    std::string item_query =
        "INSERT INTO transaction_items "
        "(transaction_id, book_id, quantity, unit_price) VALUES (" +
        std::to_string(transaction_id) + ", " +
        std::to_string(book_id) + ", " +
        std::to_string(quantity) + ", " +
        std::to_string(price) + ")";

    if (mysql_query(connection, item_query.c_str()) != 0)
    {
        return crow::response(500, "Failed to record transaction item");
    }

    // Reduce stock
    std::string stock_query =
        "UPDATE books SET quantity = quantity - " +
        std::to_string(quantity) +
        " WHERE book_id = " + std::to_string(book_id);

    if (mysql_query(connection, stock_query.c_str()) != 0)
    {
        return crow::response(500, "Failed to update stock");
    }
    }

    return crow::response(201, "Transaction completed successfully");
    
    });

    // Start server
    app.port(18080).multithreaded().run();

    // 4. Close database connection
    mysql_close(connection);

    return 0;
}