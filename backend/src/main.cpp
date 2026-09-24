#include <iostream>
#include <mysql/mysql.h>
#include "crow.h"
<<<<<<< HEAD
=======
#include <string>
>>>>>>> 4d4a055 (feat(database): Create the database and verify its functionalities)
#include <cstdlib>

int main() {
    // 1. Initialize and configure the MySQL raw database instance on launch
    MYSQL* connection = mysql_init(nullptr);
    if (!connection) {
        std::cerr << "MySQL Initialization failed!" << std::endl;
        return 1;
    }

    // Enable the cleartext password plug-in bridge to allow modern SHA2 connections
    bool enable_cleartext = true;
    mysql_options(connection, MYSQL_ENABLE_CLEARTEXT_PLUGIN, &enable_cleartext);
    const char* db_password = std::getenv("BOOKSTORE_DB_PASSWORD");

    if (!db_password)
    {
    std::cerr << "BOOKSTORE_DB_PASSWORD environment variable is not set!\n";
    mysql_close(connection);
    return 1;
    }
    // 2. Establish the connection loop pipe using your password parameters
<<<<<<< HEAD
    const char* db_password = std::getenv("BOOKSTORE_DB_PASSWORD");

    if (!db_password)
    {
    std::cerr << "BOOKSTORE_DB_PASSWORD environment variable is not set!\n";
    mysql_close(connection);
    return 1;
    }
    if (!mysql_real_connect(conn, "127.0.0.1", "root", "db_password", nullptr, 3306, nullptr, 0)) {
        std::cerr << "Database Connection Failed: " << mysql_error(conn) << std::endl;
        mysql_close(conn);
=======
    if (!mysql_real_connect(connection, "127.0.0.1", "root", db_password, "bookstore_management", 3306, nullptr, 0)) {
        std::cerr << "Database Connection Failed: " << mysql_error(connection) << std::endl;
        mysql_close(connection);
>>>>>>> 4d4a055 (feat(database): Create the database and verify its functionalities)
        return 1;
    }

    std::cout << "MySQL Database Connection Verified Successfully!" << std::endl;

    // 3. Keep the "connection" object pointer running and spin up the Crow server engine
    crow::SimpleApp app;

    // Define a basic root endpoint route that utilizes the live configuration verification status
CROW_ROUTE(app, "/books")([&connection]()
{
    if (mysql_query(connection, "SELECT book_id, title, author, isbn, category, price, quantity, minimum_stock FROM books") != 0)
    {
        return crow::response(500, "Failed to retrieve books");
    }

    MYSQL_RES* result = mysql_store_result(connection);

    if (result == nullptr)
    {
        return crow::response(500, "Failed to retrieve query result");
    }

    MYSQL_ROW row;

    while ((row = mysql_fetch_row(result)) != nullptr)
    {
        std::cout << "Book: " << row[1]
                  << " | Author: " << row[2]
                  << " | Quantity: " << row[6]
                  << '\n';
    }

    mysql_free_result(result);

    return crow::response("Books retrieved successfully.");
});

    // Fire up the local framework web server loop on network port 18080
    app.port(18080).multithreaded().run();

    // 4. Close out data paths cleanly when the server process shuts down
    mysql_close(connection);
    return 0;
}
