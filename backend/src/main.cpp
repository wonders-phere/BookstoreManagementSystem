#include <iostream>
#include <mysql/mysql.h>
#include "crow.h"
#include <cstdlib>

int main() {
    // 1. Initialize and configure the MySQL raw database instance on launch
    MYSQL* conn = mysql_init(nullptr);
    if (!conn) {
        std::cerr << "MySQL Initialization failed!" << std::endl;
        return 1;
    }

    // Enable the cleartext password plug-in bridge to allow modern SHA2 connections
    bool enable_cleartext = true;
    mysql_options(conn, MYSQL_ENABLE_CLEARTEXT_PLUGIN, &enable_cleartext);

    // 2. Establish the connection loop pipe using your password parameters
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
        return 1;
    }

    std::cout << "MySQL Database Connection Verified Successfully!" << std::endl;

    // 3. Keep the "conn" object pointer running and spin up the Crow server engine
    crow::SimpleApp app;

    // Define a basic root endpoint route that utilizes the live configuration verification status
    CROW_ROUTE(app, "/")([conn]() {
        // Quick verify execution check to make sure the connection remains alive on page loads
        if (mysql_ping(conn) == 0) {
            return "Unified Workspace Live: Crow server and MySQL database handshake are fully working together!";
        } else {
            return "Unified Workspace Error: The backend web server is live, but lost contact with the database server.";
        }
    });

    // Fire up the local framework web server loop on network port 18080
    app.port(18080).multithreaded().run();

    // 4. Close out data paths cleanly when the server process shuts down
    mysql_close(conn);
    return 0;
}
