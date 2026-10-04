#include <iostream>
#include <mysql/mysql.h>
#include "crow.h"
#include <string>
#include <cstdlib>
#include <thread>
#include <chrono>
#include <ctime>
#include <sodium.h>
#include <vector>
#include <crow/middlewares/cors.h>
#include <cstring>
#include <iomanip>

// One connection per request
MYSQL* createDatabaseConnection()
{
    MYSQL* connection = mysql_init(nullptr);

    if (!connection)
    {
        return nullptr;
    }

    bool enable_cleartext = true;

    mysql_options(
        connection,
        MYSQL_ENABLE_CLEARTEXT_PLUGIN,
        &enable_cleartext
    );

    const char* db_password =
        std::getenv("BOOKSTORE_DB_PASSWORD");

    if (!db_password)
    {
        mysql_close(connection);
        return nullptr;
    }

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
        mysql_close(connection);
        return nullptr;
    }

    return connection;
}
// RAII Wrapper to automatically close each connection
struct DatabaseConnection
{
    MYSQL* connection;

    DatabaseConnection()
    {
        connection = createDatabaseConnection();
    }

    ~DatabaseConnection()
    {
        if (connection)
        {
            mysql_close(connection);
        }
    }

    bool isValid() const
    {
        return connection != nullptr;
    }

    MYSQL* get()
    {
        return connection;
    }
};

void dailyStockCheck()
{
    DatabaseConnection db;


    if (!db.isValid())
    {
        std::cerr << "Daily stock checker failed to connect to database\n";
        return;
    }

    MYSQL* connection = db.get();
    std::string last_checked_date = "";

    while (true)
    {
        std::this_thread::sleep_for(std::chrono::seconds(30));

        // Get current local time
        std::time_t now = std::time(nullptr);
        std::tm* local_time = std::localtime(&now);

        char current_time[9];
        char current_date[11];

        std::strftime(current_time, sizeof(current_time), "%H:%M:%S", local_time);
        std::strftime(current_date, sizeof(current_date), "%Y-%m-%d", local_time);

        // Get the configured end-of-day time
        if (mysql_query(
                connection,
                "SELECT setting_value FROM settings "
                "WHERE setting_name = 'end_of_day_time'") != 0)
        {
            continue;
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            continue;
        }

        MYSQL_ROW row = mysql_fetch_row(result);

        if (row == nullptr)
        {
            mysql_free_result(result);
            continue;
        }

        std::string end_of_day_time = row[0];

        mysql_free_result(result);

        // Run the check once when the configured time is reached
        if (std::string(current_time) >= end_of_day_time &&
            last_checked_date != current_date)
        {
            if (mysql_query(
                    connection,
                    "SELECT title, quantity FROM books "
                    "WHERE quantity <= minimum_stock") == 0)
            {
                MYSQL_RES* stock_result = mysql_store_result(connection);

                if (stock_result != nullptr)
                {
                    std::string report_message = "Books almost out of stock\n";

                    int report_index = 1;

                    MYSQL_ROW stock_row;

                    while ((stock_row = mysql_fetch_row(stock_result)) != nullptr)
                    {
                        report_message +=
                        std::to_string(report_index) + ". " +
                        std::string(stock_row[0]) + ": " +
                        std::string(stock_row[1]) + "\n";

                        report_index++;
                        }

                    mysql_free_result(stock_result);

                    if (report_index > 1)
                    {
                        std::string escaped_message = report_message;

                        // Replace single quotes so the SQL string remains valid
                        size_t position = 0;

                        while ((position = escaped_message.find("'", position)) != std::string::npos)
                        {
                        escaped_message.insert(position, "'");
                        position += 2;
                        }

                        std::string report_query =
                            "INSERT INTO daily_stock_reports (report_message) VALUES ('" +
                            escaped_message + "')";

                        if (mysql_query(connection, report_query.c_str()) != 0)
                        {
                            std::cerr << "Failed to save daily stock report\n";
                        }
                    }
                }
            }

            last_checked_date = current_date;
        }
    }
}

// Password Functions
std::string hashPassword(const std::string& password)
{
    char hashed_password[crypto_pwhash_STRBYTES];

    if (crypto_pwhash_str(
            hashed_password,
            password.c_str(),
            password.length(),
            crypto_pwhash_OPSLIMIT_INTERACTIVE,
            crypto_pwhash_MEMLIMIT_INTERACTIVE) != 0)
    {
        return "";
    }

    return std::string(hashed_password);
}

bool verifyPassword(
    const std::string& password,
    const std::string& hashed_password)
{
    return crypto_pwhash_str_verify(
        hashed_password.c_str(),
        password.c_str(),
        password.length()) == 0;
}

std::string generateSessionToken()
{
    unsigned char token[32];
    char encoded_token[65];

    randombytes_buf(token, sizeof(token));

    sodium_bin2hex(
        encoded_token,
        sizeof(encoded_token),
        token,
        sizeof(token)
    );

    return std::string(encoded_token);
}

// Token validation
bool authenticateSession(
    MYSQL* connection,
    const std::string& token,
    int& user_id,
    std::string& role)
    {
    if (token.empty())
    {
        return false;
    }

    std::string query =
        "SELECT users.user_id, users.role "
        "FROM sessions "
        "JOIN users ON sessions.user_id = users.user_id "
        "WHERE sessions.token = '" +
        token +
        "' AND sessions.expires_at > NOW()";

    if (mysql_query(connection, query.c_str()) != 0)
    {
        return false;
    }

    MYSQL_RES* result = mysql_store_result(connection);

    if (result == nullptr)
    {
        return false;
    }

    MYSQL_ROW row = mysql_fetch_row(result);

    if (row == nullptr)
    {
        mysql_free_result(result);
        return false;
    }

    user_id = std::stoi(row[0]);
    role = row[1];

    mysql_free_result(result);

    return true;
    }

// Role checker
bool hasRole(
    MYSQL* connection,
    const std::string& token,
    const std::string& required_role,
    int& user_id)
{
    std::string role;

    if (!authenticateSession(connection, token, user_id, role))
    {
        return false;
    }

    return role == required_role;
}

// 
bool hasAnyRole(
    MYSQL* connection,
    const std::string& token,
    const std::vector<std::string>& allowed_roles,
    int& user_id)
{
    std::string role;

    if (!authenticateSession(connection, token, user_id, role))
    {
        return false;
    }

    for (const auto& allowed_role : allowed_roles)
    {
        if (role == allowed_role)
        {
            return true;
        }
    }

    return false;
}

// Get token
std::string getSessionToken(const crow::request& req)
{
    std::string authorization =
        req.get_header_value("Authorization");

    if (authorization.rfind("Bearer ", 0) != 0)
    {
        return "";
    }

    return authorization.substr(7);
}

// Activity log
bool logActivity(
    MYSQL* connection,
    int user_id,
    int book_id,
    const std::string& book_title,
    const std::string& activity_type,
    const std::string& description)
{
    const char* query =
        "INSERT INTO activity_logs "
        "(user_id, book_id, book_title, activity_type, description) "
        "VALUES (?, ?, ?, ?, ?)";

    MYSQL_STMT* statement =
        mysql_stmt_init(connection);

    if (statement == nullptr)
    {
        std::cerr << "Failed to initialize activity log statement"
                  << std::endl;

        return false;
    }

    if (mysql_stmt_prepare(
            statement,
            query,
            strlen(query)) != 0)
    {
        std::cerr << "Failed to prepare activity log statement: "
                  << mysql_stmt_error(statement)
                  << std::endl;

        mysql_stmt_close(statement);

        return false;
    }

    MYSQL_BIND parameters[5];
    memset(parameters, 0, sizeof(parameters));

    parameters[0].buffer_type = MYSQL_TYPE_LONG;
    parameters[0].buffer = &user_id;

    parameters[1].buffer_type = MYSQL_TYPE_LONG;
    parameters[1].buffer = &book_id;

    parameters[2].buffer_type = MYSQL_TYPE_STRING;
    parameters[2].buffer =
        const_cast<char*>(book_title.c_str());
    parameters[2].buffer_length =
        book_title.length();

    parameters[3].buffer_type = MYSQL_TYPE_STRING;
    parameters[3].buffer =
        const_cast<char*>(activity_type.c_str());
    parameters[3].buffer_length =
        activity_type.length();

    parameters[4].buffer_type = MYSQL_TYPE_STRING;
    parameters[4].buffer =
        const_cast<char*>(description.c_str());
    parameters[4].buffer_length =
        description.length();

    if (mysql_stmt_bind_param(
            statement,
            parameters) != 0)
    {
        std::cerr << "Failed to bind activity log parameters: "
                  << mysql_stmt_error(statement)
                  << std::endl;

        mysql_stmt_close(statement);

        return false;
    }

    if (mysql_stmt_execute(statement) != 0)
    {
        std::cerr << "Failed to execute activity log: "
                  << mysql_stmt_error(statement)
                  << std::endl;

        mysql_stmt_close(statement);

        return false;
    }

    mysql_stmt_close(statement);

    return true;
}

// Format Price to 2dp
std::string formatPrice(double price)
{
    std::ostringstream stream;

    stream << std::fixed
           << std::setprecision(2)
           << price;

    return stream.str();
}

int main()
{
    if (sodium_init() < 0)
    {
    std::cerr << "Failed to initialize libsodium\n";
    return 1;
    }

    // 1. Initialize
    std::cout << "Starting Bookstore Management System..."
          << std::endl;

    std::cout << "MySQL Database Connection Verified Successfully!"
              << std::endl;

    // 3. Start Crow and allow browser CORS authentication
    crow::App<crow::CORSHandler> app;
    auto& cors = app.get_middleware<crow::CORSHandler>();

    cors.global()
    .origin("*")
    .methods(
        crow::HTTPMethod::GET,
        crow::HTTPMethod::POST,
        crow::HTTPMethod::PUT,
        crow::HTTPMethod::Delete
    )
    .headers("Content-Type", "Authorization");

    // Root endpoint
    CROW_ROUTE(app, "/")([]()
    {
        return "Bookstore Management System Backend is running.";
    });

    CROW_ROUTE(app, "/trash")([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin" && role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }

        if (mysql_query(
            connection,
            "SELECT book_id, title, author, isbn, category, "
            "price, quantity, minimum_stock "
            "FROM books "
            "WHERE is_deleted = TRUE") != 0)
        {
            return crow::response(500, "Failed to retrieve deleted books");
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(500, "Failed to retrieve query result");
        }

        crow::json::wvalue deleted_books;
        int index = 0;
        MYSQL_ROW row;

        while ((row = mysql_fetch_row(result)) != nullptr)
        {
            deleted_books[index]["book_id"] = std::stoi(row[0]);
            deleted_books[index]["title"] = row[1];
            deleted_books[index]["author"] = row[2];

            if (row[3] == nullptr)
            {
                deleted_books[index]["isbn"] = nullptr;
            }
            else
            {
                deleted_books[index]["isbn"] = row[3];
            }

            if (row[4] == nullptr)
            {
                deleted_books[index]["category"] = nullptr;
            }
            else
            {
                deleted_books[index]["category"] = row[4];
            }

            deleted_books[index]["price"] = std::stod(row[5]);
            deleted_books[index]["quantity"] = std::stoi(row[6]);
            deleted_books[index]["minimum_stock"] = std::stoi(row[7]);

            index++;
        }

        mysql_free_result(result);

        return crow::response(deleted_books);
    });

    CROW_ROUTE(app, "/books/<int>/restore").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req, int book_id)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(
                401,
                "Authentication required"
            );
        }

        int user_id;
        std::string role;

        if (!authenticateSession(
            connection,
            token,
            user_id,
            role))
        {
            return crow::response(
                401,
                "Invalid or expired session"
            );
        }

        if (role != "admin" &&
            role != "storekeeper")
        {
            return crow::response(
                403,
                "Access denied"
            );
        }

        // Retrieve title
        std::string title_query =
            "SELECT title FROM books "
            "WHERE book_id = " + std::to_string(book_id) +
            " AND is_deleted = TRUE";

        if (mysql_query(connection, title_query.c_str()) != 0)
        {
            return crow::response(
                500,
                "Failed to retrieve book details"
            );
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(
                500,
                "Failed to retrieve book details"
            );
        }

        MYSQL_ROW row = mysql_fetch_row(result);

        if (row == nullptr)
        {
            mysql_free_result(result);

            return crow::response(
                404,
                "Deleted book not found"
            );
        }

        std::string title = row[0];

        mysql_free_result(result);

        std::string query =
            "UPDATE books "
            "SET is_deleted = FALSE "
            "WHERE book_id = " +
            std::to_string(book_id) +
            " AND is_deleted = TRUE";

        if (mysql_query(
            connection,
            query.c_str()) != 0)
        {
            std::cerr << "MySQL error: "
                  << mysql_error(connection)
                  << std::endl;

            return crow::response(
                500,
                "Failed to restore book"
            );
        }

        if (mysql_affected_rows(connection) == 0)
        {
            return crow::response(
                404,
                "Deleted book not found"
            );
        }

        // Log activity
        logActivity(
            connection,
            user_id,
            book_id,
            title,
            "BOOK_RESTORED",
            "Restored book \"" + title + "\" from Trash."
        );

        return crow::response(
            200,
            "Book restored successfully"
        );
    });

    // Deletion from trash
    CROW_ROUTE(app, "/trash/<int>").methods(crow::HTTPMethod::Delete)
    ([](const crow::request& req, int book_id)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(
                401,
                "Authentication required"
            );
        }

        int user_id;
        std::string role;

        if (!authenticateSession(
            connection,
            token,
            user_id,
            role))
        {
            return crow::response(
                401,
                "Invalid or expired session"
            );
        }

        if (role != "admin")
        {
            return crow::response(
                403,
                "Access denied"
            );
        }

        std::string title_query =
            "SELECT title FROM books "
            "WHERE book_id = " + std::to_string(book_id) +
            " AND is_deleted = TRUE";

        if (mysql_query(connection, title_query.c_str()) != 0)
        {
            return crow::response(
                500,
                "Failed to retrieve book details"
            );
        }

        MYSQL_RES* title_result = mysql_store_result(connection);

        if (title_result == nullptr)
        {
            return crow::response(
                500,
                "Failed to retrieve book details"
            );
        }

        MYSQL_ROW title_row = mysql_fetch_row(title_result);

        if (title_row == nullptr)
        {
            mysql_free_result(title_result);

            return crow::response(
                404,
                "Deleted book not found"
            );
        }

        std::string title = title_row[0];

        mysql_free_result(title_result);

        std::string check_query =
            "SELECT transaction_item_id "
            "FROM transaction_items "
            "WHERE book_id = " +
            std::to_string(book_id) +
            " LIMIT 1";

        if (mysql_query(
            connection,
            check_query.c_str()) != 0)
        {
            std::cerr << "MySQL error: "
                  << mysql_error(connection)
                  << std::endl;

            return crow::response(
                500,
                "Failed to check transaction history"
            );
        }

        MYSQL_RES* result =
            mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(
                500,
                "Failed to retrieve transaction history"
            );
        }

        MYSQL_ROW row = mysql_fetch_row(result);

        bool has_transaction_history = (row != nullptr);

        mysql_free_result(result);

        if (has_transaction_history)
        {
            return crow::response(
                409,
                "Cannot delete this book because it has transaction history"
            );
        }

        std::string query =
            "DELETE FROM books "
            "WHERE book_id = " +
            std::to_string(book_id) +
            " AND is_deleted = TRUE";

        if (mysql_query(
            connection,
            query.c_str()) != 0)
        {
            std::cerr << "MySQL error: "
                  << mysql_error(connection)
                  << std::endl;

            return crow::response(
                500,
                "Failed to delete book"
            );
        }

        if (mysql_affected_rows(connection) == 0)
        {
            return crow::response(
                404,
                "Deleted book not found"
            );
        }

        logActivity(
            connection,
            user_id,
            book_id,
            title,
            "BOOK_DELETED",
            "Deleted book \"" + title + "\"."
        );

        return crow::response(
            200,
            "Book deleted"
        );
    });

    // Books endpoint
    CROW_ROUTE(app, "/books")([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();

        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

       if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin" &&
            role != "cashier" &&
            role != "storekeeper")
            {
                return crow::response(403, "Access denied");
            }
        if (mysql_query(
            connection,
            "SELECT book_id, title, author, isbn, category, price, quantity, minimum_stock "
            "FROM books "
            "WHERE is_deleted = FALSE") != 0)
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
            if (row[3] == nullptr)
            {
                books[index]["isbn"] = nullptr;
            }
            else
            {
                books[index]["isbn"] = row[3];
            }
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
    ([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();

        std::string token = getSessionToken(req);

        if (token.empty())
        {
        return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin" &&
            role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }

        auto body = crow::json::load(req.body);

        if (!body)
        {
            return crow::response(400, "Invalid JSON");
        }

        std::string title = body["title"].s();
        std::string author = body["author"].s();
        std::string isbn = body["isbn"].s();
        std::string category = body["category"].s();

        if (isbn.empty())
        {
            std::string duplicate_query =
                "SELECT book_id "
                "FROM books "
                "WHERE title = ? "
                "AND author = ? ";
                MYSQL_STMT* stmt = mysql_stmt_init(connection);

            if (stmt == nullptr)
            {
                return crow::response(500, "Failed to initialize prepared statement");
            }

            if (mysql_stmt_prepare(
                stmt,
                duplicate_query.c_str(),
                duplicate_query.length()) != 0)
            {
                mysql_stmt_close(stmt);

                return crow::response(
                500,
                "Failed to prepare duplicate check"
                );
            }

            MYSQL_BIND bind[2];

            memset(bind, 0, sizeof(bind));

            bind[0].buffer_type = MYSQL_TYPE_STRING;
            bind[0].buffer = (void*)title.c_str();
            bind[0].buffer_length = title.length();

            bind[1].buffer_type = MYSQL_TYPE_STRING;
            bind[1].buffer = (void*)author.c_str();
            bind[1].buffer_length = author.length();

            if (mysql_stmt_bind_param(stmt, bind) != 0)
            {
                mysql_stmt_close(stmt);

                return crow::response(
                500,
                "Failed to bind duplicate check parameters"
                );
            }

            if (mysql_stmt_execute(stmt) != 0)
            {
                mysql_stmt_close(stmt);

                return crow::response(
                500,
                "Failed to execute duplicate check"
                );
            }

            MYSQL_BIND result_bind[1];

            memset(result_bind, 0, sizeof(result_bind));

            int existing_book_id;

            result_bind[0].buffer_type = MYSQL_TYPE_LONG;
            result_bind[0].buffer = &existing_book_id;
            result_bind[0].buffer_length = sizeof(existing_book_id);

            if (mysql_stmt_bind_result(stmt, result_bind) != 0)
            {
                mysql_stmt_close(stmt);

                return crow::response(
                500,
                "Failed to bind duplicate check result"
                );
            }

            int fetch_result = mysql_stmt_fetch(stmt);

            if (fetch_result == 0)
            {
                mysql_stmt_close(stmt);

                return crow::response(
                409,
                "A book with this title and author already exists"
                );
            }

            if (fetch_result != MYSQL_NO_DATA)
            {
                mysql_stmt_close(stmt);

                return crow::response(
                500,
                "Failed to check for duplicate book"
                );
            }

            mysql_stmt_close(stmt);

        }

        double price = body["price"].d();
        int quantity = body["quantity"].i();
        int minimum_stock = body["minimum_stock"].i();

        std::string query =
        "INSERT INTO books "
        "(title, author, isbn, category, price, quantity, minimum_stock) "
        "VALUES (?, ?, ?, ?, ?, ?, ?)"; // Placeholders

        // Initialize the prepared statement
        MYSQL_STMT* stmt = mysql_stmt_init(connection);

        if (stmt == nullptr)
        {
            return crow::response(
            500,
            "Failed to initialize prepared statement"
            );
        }

        // Prepare the prepared statement
        if (mysql_stmt_prepare(
            stmt,
            query.c_str(),
            query.length()) != 0)
        {
            mysql_stmt_close(stmt);

            return crow::response(
            500,
            "Failed to prepare book insertion"
            );
        }

        // Bind the 7 values to the 7 placeholders
        MYSQL_BIND bind[7];

        memset(bind, 0, sizeof(bind));

        bind[0].buffer_type = MYSQL_TYPE_STRING;
        bind[0].buffer = (void*)title.c_str();
        bind[0].buffer_length = title.length();

        bind[1].buffer_type = MYSQL_TYPE_STRING;
        bind[1].buffer = (void*)author.c_str();
        bind[1].buffer_length = author.length();

        if (isbn.empty())
        {
            bind[2].buffer_type = MYSQL_TYPE_NULL;
        }
        else
        {
            bind[2].buffer_type = MYSQL_TYPE_STRING;
            bind[2].buffer = (void*)isbn.c_str();
            bind[2].buffer_length = isbn.length();
        }

        bind[3].buffer_type = MYSQL_TYPE_STRING;
        bind[3].buffer = (void*)category.c_str();
        bind[3].buffer_length = category.length();

        bind[4].buffer_type = MYSQL_TYPE_DOUBLE;
        bind[4].buffer = &price;

        bind[5].buffer_type = MYSQL_TYPE_LONG;
        bind[5].buffer = &quantity;

        bind[6].buffer_type = MYSQL_TYPE_LONG;
        bind[6].buffer = &minimum_stock;

        // Bind them
        if (mysql_stmt_bind_param(stmt, bind) != 0)
        {
            mysql_stmt_close(stmt);

            return crow::response(
            500,
            "Failed to bind book insertion parameters"
            );
        }

        // Execute the prepared statement
        if (mysql_stmt_execute(stmt) != 0)
        {
            if (mysql_stmt_errno(stmt) == 1062)
            {
                mysql_stmt_close(stmt);

                return crow::response(
                409,
                "A book with this ISBN already exists"
                );
            }

            std::cerr << "MySQL error: "
              << mysql_stmt_error(stmt)
              << std::endl;

            mysql_stmt_close(stmt);

            return crow::response(
            500,
            "Failed to add book"
            );
        }

        // Get the ID of the newly inserted book
        int book_id = static_cast<int>(mysql_insert_id(connection));

        // Close the prepared statement
        mysql_stmt_close(stmt);

         // Log the activity
        logActivity(
            connection,
            user_id,
            book_id,
            title,
            "BOOK_ADDED",
            "Added book \"" + title + "\" to inventory."
        );

        return crow::response(
            201,
            "Book added successfully"
        );
    });

    CROW_ROUTE(app, "/books/<int>").methods(crow::HTTPMethod::PUT)
    ([](const crow::request& req, int book_id)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin" &&
            role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }

        // Retrieve existing details
        std::string select_query =
            "SELECT title, author, isbn, category, price, quantity, minimum_stock "
            "FROM books "
            "WHERE book_id = " +
            std::to_string(book_id) +
            " AND is_deleted = FALSE";

        if (mysql_query(
            connection,
            select_query.c_str()) != 0)
        {
            std::cerr << "MySQL error: "
              << mysql_error(connection)
              << std::endl;

            return crow::response(
                500,
                "Failed to retrieve existing book"
            );
        }

        MYSQL_RES* existing_result =
        mysql_store_result(connection);

        if (existing_result == nullptr)
        {
            return crow::response(
            500,
            "Failed to retrieve existing book"
        );
        }

        MYSQL_ROW existing_row =
            mysql_fetch_row(existing_result);

        if (existing_row == nullptr)
        {
            mysql_free_result(existing_result);

            return crow::response(
            404,
            "Book not found"
        );
        }

        // Store the values
        std::string old_title =
            existing_row[0];

        std::string old_author =
            existing_row[1];

        std::string old_isbn =
            existing_row[2] == nullptr
            ? ""
            : existing_row[2];

        std::string old_category =
            existing_row[3] == nullptr
            ? ""
            : existing_row[3];

        double old_price =
            std::stod(existing_row[4]);

        int old_quantity =
            std::stoi(existing_row[5]);

        int old_minimum_stock =
            std::stoi(existing_row[6]);

        mysql_free_result(existing_result);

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

        std::string changes;

        if (old_title != title)
        {
            changes +=
            "title: " + old_title + " -> " + title + ", ";
        }

        if (old_author != author)
        {
            changes +=
            "author: " + old_author + " -> " + author + ", ";
        }

        if (old_isbn != isbn)
        {
            changes +=
            "ISBN: " + old_isbn + " -> " + isbn + ", ";
        }

        if (old_category != category)
        {
            changes +=
            "category: " + old_category + " -> " + category + ", ";
        }

        if (old_price != price)
        {
            changes +=
            "price: " +
            formatPrice(old_price) +
            " -> " +
            formatPrice(price) +
            ", ";
        }

        if (old_quantity != quantity)
        {
            changes +=
            "quantity: " +
            std::to_string(old_quantity) +
            " -> " +
            std::to_string(quantity) +
            ", ";
        }

        if (old_minimum_stock != minimum_stock)
        {
            changes +=
            "minimum stock: " +
            std::to_string(old_minimum_stock) +
            " -> " +
            std::to_string(minimum_stock) +
            ", ";
        }

        if (!changes.empty())
        {
            changes.erase(changes.length() - 2);
        }

        if (!isbn.empty())
        {
            std::string duplicate_query =
            "SELECT book_id "
            "FROM books "
            "WHERE isbn = ? "
            "AND book_id != ?";

            MYSQL_STMT* duplicate_stmt =
            mysql_stmt_init(connection);

            if (duplicate_stmt == nullptr)
            {
                return crow::response(
                500,
                "Failed to initialize duplicate check"
            );
            }

            if (mysql_stmt_prepare(
                duplicate_stmt,
                duplicate_query.c_str(),
                duplicate_query.length()) != 0)
            {
                mysql_stmt_close(duplicate_stmt);

                return crow::response(
                500,
                "Failed to prepare duplicate check"
                );
            }

            MYSQL_BIND duplicate_bind[2];

            memset(
            duplicate_bind,
            0,
            sizeof(duplicate_bind)
            );

            duplicate_bind[0].buffer_type = MYSQL_TYPE_STRING;
            duplicate_bind[0].buffer = (void*)isbn.c_str();
            duplicate_bind[0].buffer_length = isbn.length();

            duplicate_bind[1].buffer_type = MYSQL_TYPE_LONG;
            duplicate_bind[1].buffer = &book_id;

            if (mysql_stmt_bind_param(
                duplicate_stmt,
                duplicate_bind) != 0)
            {
                mysql_stmt_close(duplicate_stmt);

                return crow::response(
                500,
                "Failed to bind duplicate check parameters"
                );
            }

            if (mysql_stmt_execute(duplicate_stmt) != 0)
            {
                mysql_stmt_close(duplicate_stmt);

                return crow::response(
                500,
                "Failed to execute duplicate check"
                );
            }

            MYSQL_BIND result_bind[1];

            memset(
            result_bind,
            0,
            sizeof(result_bind)
            );

            int existing_book_id;

            result_bind[0].buffer_type = MYSQL_TYPE_LONG;
            result_bind[0].buffer = &existing_book_id;
            result_bind[0].buffer_length =
            sizeof(existing_book_id);

            if (mysql_stmt_bind_result(
                duplicate_stmt,
                result_bind) != 0)
            {
                mysql_stmt_close(duplicate_stmt);

                return crow::response(
                500,
                "Failed to bind duplicate check result"
                );
            }

            int fetch_result =
            mysql_stmt_fetch(duplicate_stmt);

            if (fetch_result == 0)
            {
                mysql_stmt_close(duplicate_stmt);

                return crow::response(
                409,
                "A book with this ISBN already exists"
                );
            }

            if (fetch_result != MYSQL_NO_DATA)
            {
                mysql_stmt_close(duplicate_stmt);

                return crow::response(
                500,
                "Failed to check for duplicate ISBN"
                );
            }

            mysql_stmt_close(duplicate_stmt);
        }

        if (isbn.empty())
        {
            std::string duplicate_query =
            "SELECT book_id "
            "FROM books "
            "WHERE title = ? "
            "AND author = ? "
            "AND book_id != ?";

            MYSQL_STMT* duplicate_stmt =
            mysql_stmt_init(connection);

            if (duplicate_stmt == nullptr)
            {
                return crow::response(
                500,
                "Failed to initialize duplicate check"
                );
            }

            if (mysql_stmt_prepare(
                duplicate_stmt,
                duplicate_query.c_str(),
                duplicate_query.length()) != 0)
            {
                mysql_stmt_close(duplicate_stmt);

                return crow::response(
                500,
                "Failed to prepare duplicate check"
                );
            }

            MYSQL_BIND duplicate_bind[3];

            memset(
                duplicate_bind,
                0,
                sizeof(duplicate_bind)
            );

            duplicate_bind[0].buffer_type = MYSQL_TYPE_STRING;
            duplicate_bind[0].buffer = (void*)title.c_str();
            duplicate_bind[0].buffer_length = title.length();

            duplicate_bind[1].buffer_type = MYSQL_TYPE_STRING;
            duplicate_bind[1].buffer = (void*)author.c_str();
            duplicate_bind[1].buffer_length = author.length();

            duplicate_bind[2].buffer_type = MYSQL_TYPE_LONG;
            duplicate_bind[2].buffer = &book_id;

            if (mysql_stmt_bind_param(
                duplicate_stmt,
                duplicate_bind) != 0)
            {
                mysql_stmt_close(duplicate_stmt);

                return crow::response(
                500,
                "Failed to bind duplicate check parameters"
                );
            }

            if (mysql_stmt_execute(duplicate_stmt) != 0)
            {
                mysql_stmt_close(duplicate_stmt);

                return crow::response(
                500,
                "Failed to execute duplicate check"
                );
            }

            MYSQL_BIND result_bind[1];

            memset(
                result_bind,
                0,
                sizeof(result_bind)
            );

            int existing_book_id;

            result_bind[0].buffer_type = MYSQL_TYPE_LONG;
            result_bind[0].buffer = &existing_book_id;
            result_bind[0].buffer_length =
            sizeof(existing_book_id);

            if (mysql_stmt_bind_result(
                duplicate_stmt,
                result_bind) != 0)
            {
                mysql_stmt_close(duplicate_stmt);

                return crow::response(
                500,
                "Failed to bind duplicate check result"
                );
            }

            int fetch_result =
                mysql_stmt_fetch(duplicate_stmt);

            if (fetch_result == 0)
            {
                mysql_stmt_close(duplicate_stmt);

                return crow::response(
                409,
                "A book with this title and author already exists"
                );
            }

            if (fetch_result != MYSQL_NO_DATA)
            {
                mysql_stmt_close(duplicate_stmt);

                return crow::response(
                500,
                "Failed to check for duplicate book"
            );
            }

            mysql_stmt_close(duplicate_stmt);
        }

        std::string query =
        "UPDATE books SET "
        "title = ?, "
        "author = ?, "
        "isbn = ?, "
        "category = ?, "
        "price =  ?, "
        "quantity =   ?, "
        "minimum_stock = ? "
        "WHERE book_id = ?";

        // Initialize the prepared statement
        MYSQL_STMT* stmt = mysql_stmt_init(connection);

        if (stmt == nullptr)
        {
            return crow::response(
            500,
            "Failed to initialize prepared statement"
            );
        }

         // Prepare the prepared statement
        if (mysql_stmt_prepare(
            stmt,
            query.c_str(),
            query.length()) != 0)
        {
            mysql_stmt_close(stmt);

            return crow::response(
            500,
            "Failed to prepare book update"
            );
        }

        // Bind the 8 values to the 8 placeholders
        MYSQL_BIND bind[8];

        memset(bind, 0, sizeof(bind));

        bind[0].buffer_type = MYSQL_TYPE_STRING;
        bind[0].buffer = (void*)title.c_str();
        bind[0].buffer_length = title.length();

        bind[1].buffer_type = MYSQL_TYPE_STRING;
        bind[1].buffer = (void*)author.c_str();
        bind[1].buffer_length = author.length();

        if (isbn.empty())
        {
            bind[2].buffer_type = MYSQL_TYPE_NULL;
        }
        else
        {
            bind[2].buffer_type = MYSQL_TYPE_STRING;
            bind[2].buffer = (void*)isbn.c_str();
            bind[2].buffer_length = isbn.length();
        }

        bind[3].buffer_type = MYSQL_TYPE_STRING;
        bind[3].buffer = (void*)category.c_str();
        bind[3].buffer_length = category.length();

        bind[4].buffer_type = MYSQL_TYPE_DOUBLE;
        bind[4].buffer = &price;

        bind[5].buffer_type = MYSQL_TYPE_LONG;
        bind[5].buffer = &quantity;

        bind[6].buffer_type = MYSQL_TYPE_LONG;
        bind[6].buffer = &minimum_stock;

        bind[7].buffer_type = MYSQL_TYPE_LONG;
        bind[7].buffer = &book_id;

        // Bind them
        if (mysql_stmt_bind_param(stmt, bind) != 0)
        {
            mysql_stmt_close(stmt);

            return crow::response(
            500,
            "Failed to bind book update parameters"
            );
        }

        // Execute the prepared statement
        if (mysql_stmt_execute(stmt) != 0)
        {
            if (mysql_stmt_errno(stmt) == 1062)
            {
                mysql_stmt_close(stmt);

                return crow::response(
                409,
                "A book with this ISBN already exists"
                );
            }

            std::cerr << "MySQL error: "
              << mysql_stmt_error(stmt)
              << std::endl;

            mysql_stmt_close(stmt);

            return crow::response(
            500,
            "Failed to edit book"
            );
        }

        // Close the prepared statement
        mysql_stmt_close(stmt);

        // Log the activity
        if (!changes.empty())
        {
            std::string activity_description =
            "Updated book \"" +
            title +
            "\": " +
            changes +
            ".";

            logActivity(
                connection,
                user_id,
                book_id,
                title,
                "BOOK_UPDATED",
                activity_description
            );
        }

        return crow::response(
            200,
            "Book edited successfully"
        );

    }); 

    CROW_ROUTE(app, "/books/<int>").methods(crow::HTTPMethod::Delete)
    ([](const crow::request& req, int book_id)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin" &&
            role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }

        // Retrieve book title
        std::string title_query =
            "SELECT title FROM books "
            "WHERE book_id = " + std::to_string(book_id) +
            " AND is_deleted = FALSE";

        if (mysql_query(connection, title_query.c_str()) != 0)
        {
            return crow::response(500, "Failed to retrieve book details");
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(500, "Failed to retrieve book details");
        }

        MYSQL_ROW row = mysql_fetch_row(result);

        if (row == nullptr)
        {
            mysql_free_result(result);
            return crow::response(404, "Book not found");
        }

        std::string title = row[0];
        mysql_free_result(result);

        std::string query =
            "UPDATE books "
            "SET is_deleted = TRUE "
            "WHERE book_id = " +
            std::to_string(book_id) +
            " AND is_deleted = FALSE";

        if (mysql_query(connection, query.c_str()) != 0)
        {
            return crow::response(500, "Failed to delete book");
        }

        if (mysql_affected_rows(connection) == 0)
        {
            return crow::response(404, "Book not found");
        }

        logActivity(
            connection,
            user_id,
            book_id,
            title,
            "BOOK_TRASHED",
            "Moved book \"" + title + "\" to Trash."
        );

        return crow::response(200, "Book deleted successfully");
    });
    
    CROW_ROUTE(app, "/books/<int>/restock").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req, int book_id)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

       if (role != "admin" &&
            role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }

        // Get book title
        std::string title_query =
            "SELECT title FROM books "
            "WHERE book_id = " +
            std::to_string(book_id) +
            " AND is_deleted = FALSE";

        if (mysql_query(connection, title_query.c_str()) != 0)
        {
            return crow::response(500, "Failed to find book");
        }

        MYSQL_RES* title_result = mysql_store_result(connection);

        if (!title_result)
        {
            return crow::response(500, "Failed to retrieve book");
        }

        MYSQL_ROW title_row = mysql_fetch_row(title_result);

        if (!title_row)
        {
            mysql_free_result(title_result);
            return crow::response(404, "Book not found");
        }

        std::string book_title = title_row[0];

        mysql_free_result(title_result);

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

        MYSQL_STMT* statement = mysql_stmt_init(connection);

        if (!statement)
        {
            return crow::response(
                500,
                "Failed to initialize database statement"
            );
        }

        const char* query =
            "UPDATE books "
            "SET quantity = quantity + ? "
            "WHERE book_id = ? "
            "AND is_deleted = FALSE";

        if (mysql_stmt_prepare(
            statement,
            query,
            strlen(query)) != 0)
        {
            mysql_stmt_close(statement);

            return crow::response(
                500,
                "Failed to prepare restock statement"
            );
        }

        MYSQL_BIND parameters[2];
        memset(parameters, 0, sizeof(parameters));

        parameters[0].buffer_type = MYSQL_TYPE_LONG;

        parameters[0].buffer = &restock_quantity;

        parameters[1].buffer_type = MYSQL_TYPE_LONG;

        parameters[1].buffer = &book_id;

        if (mysql_stmt_bind_param(
            statement,
            parameters) != 0)
        {
            mysql_stmt_close(statement);

            return crow::response(
                500,
                "Failed to bind restock parameters"
            );
        }

        if (mysql_stmt_execute(statement) != 0)
        {
            mysql_stmt_close(statement);

            return crow::response(
                500,
                "Failed to restock book"
            );
        }

        if (mysql_stmt_affected_rows(statement) == 0)
        {
            mysql_stmt_close(statement);

            return crow::response(
                404,
                "Book not found"
            );
        }

        mysql_stmt_close(statement);

        std::string activity_description =
            "Restocked book \"" +
            book_title +
            "\": added " +
            std::to_string(restock_quantity) +
            " copies to inventory.";

        logActivity(
            connection,
            user_id,
            book_id,
            book_title,
            "BOOK_RESTOCKED",
            activity_description
        );

        return crow::response(
            200, 
            "Book restocked successfully"
        );
    });

    // End-of-day setting
    CROW_ROUTE(app, "/settings/end-of-day")
    ([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
        return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }
        if (mysql_query(connection,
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
    ([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();  
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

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

    // Low-stock check -- finds books currently at/below minimum stock.
    CROW_ROUTE(app, "/stock-check")
    ([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);
        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin" && role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }
        if (mysql_query(connection,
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

    // Generate a current stock report
    CROW_ROUTE(app, "/stock-report")
    ([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);
        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin" && role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }
        if (mysql_query(connection,
            "SELECT title, quantity FROM books WHERE quantity <= minimum_stock") != 0)
        {
            return crow::response(500, "Failed to generate stock report");
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(500, "Failed to retrieve stock report");
        }

        crow::json::wvalue report;

        report["title"] = "Books almost out of stock";

        int index = 0;

        MYSQL_ROW row;

        while ((row = mysql_fetch_row(result)) != nullptr)
        {
            report["books"][index]["title"] = row[0];
            report["books"][index]["quantity"] = std::stoi(row[1]);

            index++;
        }

        mysql_free_result(result);

        return crow::response(report);
    });

    // Retrieve the saved automatic daily reports
    CROW_ROUTE(app, "/daily-stock-report")([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin" && role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }
        if (mysql_query(connection,
            "SELECT report_id, report_message, is_read, created_at "
            "FROM daily_stock_reports "
            "ORDER BY created_at DESC") != 0)
        {
            return crow::response(500, "Failed to retrieve daily stock reports");
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(500, "Failed to retrieve reports");
        }

        crow::json::wvalue reports;

        int index = 0;

        MYSQL_ROW row;

        while ((row = mysql_fetch_row(result)) != nullptr)
        {
            reports[index]["report_id"] = std::stoi(row[0]);
            reports[index]["report_message"] = row[1];
            reports[index]["is_read"] = std::stoi(row[2]);
            reports[index]["created_at"] = row[3];

            index++;
        }

        mysql_free_result(result);

        return crow::response(reports);
    });

    // Sales / Transactions
    CROW_ROUTE(app, "/transactions").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(
                401,
                "Authentication required"
            );
        }

        int authenticated_user_id;
        std::string role;

        if (!authenticateSession(
                connection,
                token,
                authenticated_user_id,
                role))
        {
            return crow::response(
                401,
                "Invalid or expired session"
            );
        }

        if (role != "admin" && role != "cashier")
        {
            return crow::response(
                403,
                "Access denied"
            );
        }

        auto body = crow::json::load(req.body);

        if (!body)
        {
            return crow::response(
                400,
                "Invalid JSON"
            );
        }

        auto items = body["items"];

        if (!items || items.size() == 0)
        {
            return crow::response(
                400,
                "Transaction must contain at least one item"
            );
        }

        /* Start database transaction. */
        if (mysql_query(connection, "START TRANSACTION") != 0)
        {
            return crow::response(
                500,
                "Failed to start transaction"
            );
        }

        double total_amount = 0.0;

        /* Store book information so we do not have to retrieve prices again later. */
        struct SaleItem
        {
            int book_id;
            int quantity;
            double price;
            std::string title;
        };

        std::vector<SaleItem> sale_items;

        /* Check every requested book and calculate the total using database prices.*/
        for (const auto& item : items)
        {
            int book_id = item["book_id"].i();
            int quantity = item["quantity"].i();

            if (quantity <= 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    400,
                    "Quantity must be greater than zero"
                );
            }

            /* Retrieve book information using a prepared statement.*/
            MYSQL_STMT* statement =
                mysql_stmt_init(connection);

            if (!statement)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to initialize database statement"
                );
            }

            const char* query =
                "SELECT title, price, quantity "
                "FROM books "
                "WHERE book_id = ? "
                "AND is_deleted = FALSE";

            if (mysql_stmt_prepare(
                    statement,
                    query,
                    strlen(query)) != 0)
            {
                mysql_stmt_close(statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to prepare book query"
                );
            }

            MYSQL_BIND parameters[1];
            memset(parameters, 0, sizeof(parameters));

            parameters[0].buffer_type =
                MYSQL_TYPE_LONG;

            parameters[0].buffer =
                &book_id;

            if (mysql_stmt_bind_param(
                    statement,
                    parameters) != 0)
            {
                mysql_stmt_close(statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to bind book parameter"
                );
            }

            if (mysql_stmt_execute(statement) != 0)
            {
                mysql_stmt_close(statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to retrieve book"
                );
            }

            char title_buffer[256];
            double price = 0.0;
            int available_quantity = 0;

            MYSQL_BIND result_bindings[3];
            memset(result_bindings, 0, sizeof(result_bindings));

            unsigned long title_length = 0;

            result_bindings[0].buffer_type =
                MYSQL_TYPE_STRING;

            result_bindings[0].buffer =
                title_buffer;

            result_bindings[0].buffer_length =
                sizeof(title_buffer);

            result_bindings[0].length =
                &title_length;

            result_bindings[1].buffer_type =
                MYSQL_TYPE_DOUBLE;

            result_bindings[1].buffer =
                &price;

            result_bindings[2].buffer_type =
                MYSQL_TYPE_LONG;

            result_bindings[2].buffer =
                &available_quantity;

            if (mysql_stmt_bind_result(
                    statement,
                    result_bindings) != 0)
            {
                mysql_stmt_close(statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to bind book result"
                );
            }

            if (mysql_stmt_store_result(statement) != 0)
            {
                mysql_stmt_close(statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to store book result"
                );
            }

            int fetch_result =
                mysql_stmt_fetch(statement);

            if (fetch_result == MYSQL_NO_DATA)
            {
                mysql_stmt_free_result(statement);
                mysql_stmt_close(statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    404,
                    "Book not found"
                );
            }

            mysql_stmt_free_result(statement);
            mysql_stmt_close(statement);

            std::string title(
                title_buffer,
                title_length
            );

            if (quantity > available_quantity)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    400,
                    "Insufficient stock for \"" +
                    title +
                    "\""
                );
            }

            total_amount +=
                price * quantity;

            SaleItem sale_item;

            sale_item.book_id = book_id;
            sale_item.quantity = quantity;
            sale_item.price = price;
            sale_item.title = title;

            sale_items.push_back(sale_item);
        }

        /*Create the transaction. */
        MYSQL_STMT* transaction_statement =
            mysql_stmt_init(connection);

        if (!transaction_statement)
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to initialize transaction statement"
            );
        }

        const char* transaction_query =
            "INSERT INTO transactions "
            "(user_id, total_amount) "
            "VALUES (?, ?)";

        if (mysql_stmt_prepare(
                transaction_statement,
                transaction_query,
                strlen(transaction_query)) != 0)
        {
            mysql_stmt_close(transaction_statement);
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to prepare transaction statement"
            );
        }

        MYSQL_BIND transaction_parameters[2];
        memset(
            transaction_parameters,
            0,
            sizeof(transaction_parameters)
        );

        transaction_parameters[0].buffer_type =
            MYSQL_TYPE_LONG;

        transaction_parameters[0].buffer =
            &authenticated_user_id;

        transaction_parameters[1].buffer_type =
            MYSQL_TYPE_DOUBLE;

        transaction_parameters[1].buffer =
            &total_amount;

        if (mysql_stmt_bind_param(
                transaction_statement,
                transaction_parameters) != 0)
        {
            mysql_stmt_close(transaction_statement);
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to bind transaction parameters"
            );
        }

        if (mysql_stmt_execute(
                transaction_statement) != 0)
        {
            mysql_stmt_close(transaction_statement);
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to create transaction"
            );
        }

        unsigned long long transaction_id =
            mysql_stmt_insert_id(
                transaction_statement
            );

        mysql_stmt_close(transaction_statement);

        /*Record each item and reduce its stock.*/
        for (const auto& sale_item : sale_items)
        {
            /* Insert transaction item.*/
            MYSQL_STMT* item_statement =
                mysql_stmt_init(connection);

            if (!item_statement)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to initialize transaction item statement"
                );
            }

            const char* item_query =
                "INSERT INTO transaction_items "
                "(transaction_id, book_id, quantity, unit_price) "
                "VALUES (?, ?, ?, ?)";

            if (mysql_stmt_prepare(
                    item_statement,
                    item_query,
                    strlen(item_query)) != 0)
            {
                mysql_stmt_close(item_statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to prepare transaction item statement"
                );
            }

            int book_id = sale_item.book_id;
            int quantity = sale_item.quantity;
            double price = sale_item.price;

            MYSQL_BIND item_parameters[4];

            memset(
                item_parameters,
                0,
                sizeof(item_parameters)
            );

            item_parameters[0].buffer_type =
                MYSQL_TYPE_LONGLONG;

            item_parameters[0].buffer =
                &transaction_id;

            item_parameters[1].buffer_type =
                MYSQL_TYPE_LONG;

            item_parameters[1].buffer =
                &book_id;

            item_parameters[2].buffer_type =
                MYSQL_TYPE_LONG;

            item_parameters[2].buffer =
                &quantity;

            item_parameters[3].buffer_type =
                MYSQL_TYPE_DOUBLE;

            item_parameters[3].buffer =
                &price;

            if (mysql_stmt_bind_param(
                    item_statement,
                    item_parameters) != 0)
            {
                mysql_stmt_close(item_statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to bind transaction item"
                );
            }

            if (mysql_stmt_execute(item_statement) != 0)
            {
                mysql_stmt_close(item_statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to record transaction item"
                );
            }

            mysql_stmt_close(item_statement);

            /* Reduce stock.*/
            MYSQL_STMT* stock_statement =
                mysql_stmt_init(connection);

            if (!stock_statement)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to initialize stock statement"
                );
            }

            const char* stock_query =
                "UPDATE books "
                "SET quantity = quantity - ? "
                "WHERE book_id = ? "
                "AND is_deleted = FALSE "
                "AND quantity >= ?";

            if (mysql_stmt_prepare(
                    stock_statement,
                    stock_query,
                    strlen(stock_query)) != 0)
            {
                mysql_stmt_close(stock_statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to prepare stock statement"
                );
            }

            MYSQL_BIND stock_parameters[3];
            memset(
                stock_parameters,
                0,
                sizeof(stock_parameters)
            );

            stock_parameters[0].buffer_type =
                MYSQL_TYPE_LONG;

            stock_parameters[0].buffer =
                const_cast<int*>(
                    &sale_item.quantity
                );

            stock_parameters[1].buffer_type =
                MYSQL_TYPE_LONG;

            stock_parameters[1].buffer =
                const_cast<int*>(
                    &sale_item.book_id
                );

            stock_parameters[2].buffer_type =
                MYSQL_TYPE_LONG;

            stock_parameters[2].buffer =
                const_cast<int*>(
                    &sale_item.quantity
                );

            if (mysql_stmt_bind_param(
                    stock_statement,
                    stock_parameters) != 0)
            {
                mysql_stmt_close(stock_statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to bind stock parameters"
                );
            }

            if (mysql_stmt_execute(stock_statement) != 0)
            {
                mysql_stmt_close(stock_statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to update stock"
                );
            }

            if (mysql_stmt_affected_rows(
                    stock_statement) == 0)
            {
                mysql_stmt_close(stock_statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    400,
                    "Insufficient stock"
                );
            }

            mysql_stmt_close(stock_statement);

            /* Check whether the book is now out of stock.*/
            MYSQL_STMT* notification_statement =
                mysql_stmt_init(connection);

            if (!notification_statement)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to initialize stock check"
                );
            }

            const char* notification_check_query =
                "SELECT quantity "
                "FROM books "
                "WHERE book_id = ?";

            if (mysql_stmt_prepare(
                    notification_statement,
                    notification_check_query,
                    strlen(notification_check_query)) != 0)
            {
                mysql_stmt_close(notification_statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to prepare stock check"
                );
            }

            MYSQL_BIND notification_parameters[1];
            memset(
                notification_parameters,
                0,
                sizeof(notification_parameters)
            );

            notification_parameters[0].buffer_type =
                MYSQL_TYPE_LONG;

            notification_parameters[0].buffer =
                const_cast<int*>(
                    &sale_item.book_id
                );

            if (mysql_stmt_bind_param(
                    notification_statement,
                    notification_parameters) != 0)
            {
                mysql_stmt_close(notification_statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to bind stock check"
                );
            }

            if (mysql_stmt_execute(
                    notification_statement) != 0)
            {
                mysql_stmt_close(notification_statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to check updated stock"
                );
            }

            int updated_quantity = 0;

            MYSQL_BIND notification_result[1];
            memset(
                notification_result,
                0,
                sizeof(notification_result)
            );

            notification_result[0].buffer_type =
                MYSQL_TYPE_LONG;

            notification_result[0].buffer =
                &updated_quantity;

            if (mysql_stmt_bind_result(
                    notification_statement,
                    notification_result) != 0)
            {
                mysql_stmt_close(notification_statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to retrieve updated stock"
                );
            }

            mysql_stmt_store_result(
                notification_statement
            );

            if (mysql_stmt_fetch(
                    notification_statement) == 0)
            {
                if (updated_quantity == 0)
                {
                    MYSQL_STMT* insert_notification =
                        mysql_stmt_init(connection);

                    if (!insert_notification)
                    {
                        mysql_stmt_free_result(
                            notification_statement
                        );
                        mysql_stmt_close(
                            notification_statement
                        );
                        mysql_query(
                            connection,
                            "ROLLBACK"
                        );

                        return crow::response(
                            500,
                            "Failed to initialize notification statement"
                        );
                    }

                    const char* notification_query =
                        "INSERT INTO notifications "
                        "(book_id, message) "
                        "VALUES (?, ?)";

                    if (mysql_stmt_prepare(
                            insert_notification,
                            notification_query,
                            strlen(notification_query)) != 0)
                    {
                        mysql_stmt_close(
                            insert_notification
                        );
                        mysql_stmt_free_result(
                            notification_statement
                        );
                        mysql_stmt_close(
                            notification_statement
                        );
                        mysql_query(
                            connection,
                            "ROLLBACK"
                        );

                        return crow::response(
                            500,
                            "Failed to prepare notification statement"
                        );
                    }

                    std::string message =
                        sale_item.title +
                        " is out of stock.";

                    MYSQL_BIND notification_bind[2];
                    memset(
                        notification_bind,
                        0,
                        sizeof(notification_bind)
                    );

                    unsigned long message_length =
                        static_cast<unsigned long>(
                            message.length()
                        );

                    notification_bind[0].buffer_type =
                        MYSQL_TYPE_LONG;

                    notification_bind[0].buffer =
                        const_cast<int*>(
                            &sale_item.book_id
                        );

                    notification_bind[1].buffer_type =
                        MYSQL_TYPE_STRING;

                    notification_bind[1].buffer =
                        const_cast<char*>(
                            message.c_str()
                        );

                    notification_bind[1].buffer_length =
                        message_length;

                    if (mysql_stmt_bind_param(
                            insert_notification,
                            notification_bind) != 0)
                    {
                        mysql_stmt_close(
                            insert_notification
                        );
                        mysql_stmt_free_result(
                            notification_statement
                        );
                        mysql_stmt_close(
                            notification_statement
                        );
                        mysql_query(
                            connection,
                            "ROLLBACK"
                        );

                        return crow::response(
                            500,
                            "Failed to bind notification parameters"
                        );
                    }

                    if (mysql_stmt_execute(
                            insert_notification
                        ) != 0)
                    {
                        mysql_stmt_close(
                            insert_notification
                        );
                        mysql_stmt_free_result(
                            notification_statement
                        );
                        mysql_stmt_close(
                            notification_statement
                        );
                        mysql_query(
                            connection,
                            "ROLLBACK"
                        );

                        return crow::response(
                            500,
                            "Failed to create notification"
                        );
                    }

                    mysql_stmt_close(
                        insert_notification
                    );
                }
            }

            mysql_stmt_free_result(
                notification_statement
            );

            mysql_stmt_close(
                notification_statement
            );

            /* Record activity.*/
            std::string activity_description =
                "Sold " +
                std::to_string(
                    sale_item.quantity
                ) +
                " copies of \"" +
                sale_item.title +
                "\".";

            logActivity(
                connection,
                authenticated_user_id,
                sale_item.book_id,
                sale_item.title,
                "BOOK_SOLD",
                activity_description
            );
        }

        /* Everything succeeded.*/
        if (mysql_query(connection, "COMMIT") != 0)
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to complete transaction"
            );
        }

        return crow::response(
            201,
            "Transaction completed successfully"
        );
    });


    // Notifications
    CROW_ROUTE(app, "/notifications")
    ([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin" &&
            role != "cashier" &&
            role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }

        if (mysql_query(
            connection,
            "SELECT notification_id, book_id, message, is_read, created_at "
            "FROM notifications "
            "ORDER BY created_at DESC") != 0)
        {
            return crow::response(500, "Failed to retrieve notifications");
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(500, "Failed to retrieve notification data");
        }

        crow::json::wvalue notifications;

        int index = 0;

        MYSQL_ROW row;

        while ((row = mysql_fetch_row(result)) != nullptr)
        {
            notifications[index]["notification_id"] = std::stoi(row[0]);
            notifications[index]["book_id"] = std::stoi(row[1]);
            notifications[index]["message"] = row[2];
            notifications[index]["is_read"] = std::stoi(row[3]);
            notifications[index]["created_at"] = row[4];

            index++;
        }

        mysql_free_result(result);

        return crow::response(notifications);
    });

    // Login endpoint
    CROW_ROUTE(app, "/login").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        auto body = crow::json::load(req.body);

        if (!body)
        {
            return crow::response(400, "Invalid JSON");
        }

        if (!body.has("username") || !body.has("password"))
        {
            return crow::response(400, "Username and password are required");
        }

        std::string username = body["username"].s();
        std::string password = body["password"].s();

        if (username.empty() || password.empty())
        {
            return crow::response(400, "Username and password cannot be empty");
        }

        MYSQL_STMT* statement = mysql_stmt_init(connection);

        if (statement == nullptr)
        {
            return crow::response(500, "Failed to initialize database statement");
        }

        const char* query =
            "SELECT user_id, full_name, password_hash, role "
            "FROM users WHERE username = ?";

        if (mysql_stmt_prepare(statement, query, strlen(query)) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to prepare login query");
        }

        MYSQL_BIND input_bind[1]{};

        input_bind[0].buffer_type = MYSQL_TYPE_STRING;
        input_bind[0].buffer = username.data();
        input_bind[0].buffer_length = username.length();

        if (mysql_stmt_bind_param(statement, input_bind) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to bind username");
        }

        if (mysql_stmt_execute(statement) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to execute login query");
        }

        MYSQL_BIND output_bind[4]{};

        int user_id;
        char full_name[101];
        char password_hash[256];
        char role[20];

        unsigned long full_name_length;
        unsigned long password_hash_length;
        unsigned long role_length;

        output_bind[0].buffer_type = MYSQL_TYPE_LONG;
        output_bind[0].buffer = &user_id;

        output_bind[1].buffer_type = MYSQL_TYPE_STRING;
        output_bind[1].buffer = full_name;
        output_bind[1].buffer_length = sizeof(full_name);
        output_bind[1].length = &full_name_length;

        output_bind[2].buffer_type = MYSQL_TYPE_STRING;
        output_bind[2].buffer = password_hash;
        output_bind[2].buffer_length = sizeof(password_hash);
        output_bind[2].length = &password_hash_length;

        output_bind[3].buffer_type = MYSQL_TYPE_STRING;
        output_bind[3].buffer = role;
        output_bind[3].buffer_length = sizeof(role);
        output_bind[3].length = &role_length;

        if (mysql_stmt_bind_result(statement, output_bind) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to bind login result");
        }

        int fetch_result = mysql_stmt_fetch(statement);

        if (fetch_result == MYSQL_NO_DATA)
        {
            mysql_stmt_close(statement);
            return crow::response(401, "Invalid username or password");
        }

        if (fetch_result != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to retrieve user");
        }

        full_name[full_name_length] = '\0';
        password_hash[password_hash_length] = '\0';
        role[role_length] = '\0';

        std::string stored_hash(password_hash);

        mysql_stmt_close(statement);

        if (!verifyPassword(password, stored_hash))
        {
            return crow::response(401, "Invalid username or password");
        }


        // Generate token
        std::string session_token = generateSessionToken();
        std::string session_query =
        "INSERT INTO sessions (user_id, token, expires_at) "
        "VALUES (" +
        std::to_string(user_id) + ", '" +
        session_token + "', DATE_ADD(NOW(), INTERVAL 1 DAY))";

        if (mysql_query(connection, session_query.c_str()) != 0)
        {
            return crow::response(500, "Failed to create session");
        }
        crow::json::wvalue response;

        response["message"] = "Login successful";
        response["user_id"] = user_id;
        response["full_name"] = std::string(full_name);
        response["username"] = username;
        response["role"] = std::string(role);
        response["token"] = session_token;

        return crow::response(200, response);
    });

    // User Creation by admin
     CROW_ROUTE(app, "/users").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

        auto body = crow::json::load(req.body);

        if (!body)
        {
            return crow::response(400, "Invalid JSON");
        }

        std::string full_name = body["full_name"].s();
        std::string username = body["username"].s();
        std::string password = body["password"].s();
        std::string new_role = body["role"].s();

        if (full_name.empty() ||
            username.empty() ||
            password.empty() ||
            new_role.empty())
        {
            return crow::response(400, "All fields are required");
        }

        if (new_role != "admin" &&
            new_role != "cashier" &&
            new_role != "storekeeper")
        {
            return crow::response(400, "Invalid role");
        }

        std::string password_hash = hashPassword(password);

        if (password_hash.empty())
        {
            return crow::response(500, "Failed to hash password");
        }

        std::string query =
            "INSERT INTO users "
            "(full_name, username, password_hash, role) "
            "VALUES ('" + full_name + "', '" +
            username + "', '" +
            password_hash + "', '" +
            new_role + "')";

        if (mysql_query(connection, query.c_str()) != 0)
        {
            return crow::response(500, "Failed to create user");
        }

        return crow::response(201, "User created successfully");
    });

    // Get user list (By admin)
    CROW_ROUTE(app, "/users").methods(crow::HTTPMethod::GET)
    ([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

        if (mysql_query( connection,
            "SELECT user_id, full_name, username, role FROM users") != 0)
        {
            return crow::response(500, "Failed to retrieve users");
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(500, "Failed to retrieve user data");
        }

        crow::json::wvalue users;

        int index = 0;

        MYSQL_ROW row;

        while ((row = mysql_fetch_row(result)) != nullptr)
        {
            users[index]["user_id"] = std::stoi(row[0]);
            users[index]["full_name"] = row[1];
            users[index]["username"] = row[2];
            users[index]["role"] = row[3];

            index++;
        }

        mysql_free_result(result);

        return crow::response(users);
    });

    // Lets the admin update the user's name, username, role, and optionally password
    CROW_ROUTE(app, "/users/<int>").methods(crow::HTTPMethod::PUT)
    ([](const crow::request& req, int target_user_id)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

        auto body = crow::json::load(req.body);

        if (!body)
        {
            return crow::response(400, "Invalid JSON");
        }

        std::string full_name = body["full_name"].s();
        std::string username = body["username"].s();
        std::string new_role = body["role"].s();

        if (full_name.empty() ||
            username.empty() ||
            new_role.empty())
        {
            return crow::response(400, "Full name, username and role are required");
        }

        if (new_role != "admin" &&
            new_role != "cashier" &&
            new_role != "storekeeper")
        {
            return crow::response(400, "Invalid role");
        }

        std::string query =
            "UPDATE users SET "
            "full_name = '" + full_name + "', "
            "username = '" + username + "', "
            "role = '" + new_role + "'";

        if (body.has("password"))
        {
            std::string password = body["password"].s();

            if (!password.empty())
            {   
                std::string password_hash = hashPassword(password);

                if (password_hash.empty())
                {
                    return crow::response(500, "Failed to hash password");
                }

                query += ", password_hash = '" + password_hash + "'";
            }
        }

        query +=
            " WHERE user_id = " +
            std::to_string(target_user_id);

        if (mysql_query(connection, query.c_str()) != 0)
        {
            std::cerr << "MySQL error: "
                      << mysql_error(connection)
                      << std::endl;

            return crow::response(500, "Failed to update user");
        }

        if (mysql_affected_rows(connection) == 0)
        {
            return crow::response(404, "User not found");
        }

        return crow::response(200, "User updated successfully");
    });

    // Delete users
    CROW_ROUTE(app, "/users/<int>").methods(crow::HTTPMethod::Delete)
    ([](const crow::request& req, int target_user_id)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(401, "Authentication required");
        }

        int user_id;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

        if (target_user_id == user_id)
        {
            return crow::response(400, "You cannot delete your own account");
        }

        std::string query =
            "DELETE FROM users WHERE user_id = " +
            std::to_string(target_user_id);

        if (mysql_query(connection, query.c_str()) != 0)
        {
            std::cerr << "MySQL error: "
                      << mysql_error(connection)
                      << std::endl;

            return crow::response(500, "Failed to delete user");
        }

        if (mysql_affected_rows(connection) == 0)
        {
            return crow::response(404, "User not found");
        }

        return crow::response(200, "User deleted successfully");
    });

    // Activity logs
    CROW_ROUTE(app, "/activity-logs").methods(crow::HTTPMethod::Get)
    ([](const crow::request& req)
    {
        DatabaseConnection db;

        if (!db.isValid())
        {
            return crow::response(500, "Database connection failed");
        }

        MYSQL* connection = db.get();
        std::string token = getSessionToken(req);

        if (token.empty())
        {
            return crow::response(
                401,
                "Authentication required"
            );
        }

        int user_id;
        std::string role;

        if (!authenticateSession(
            connection,
            token,
            user_id,
            role))
        {
            return crow::response(
                401,
                "Invalid or expired session"
            );
        }

        if (role != "admin")
        {
            return crow::response(
                403,
                "Access denied"
            );
        }

        const char* query =
            "SELECT "
            "activity_logs.activity_id, "
            "users.username, "
            "activity_logs.book_title, "
            "activity_logs.activity_type, "
            "activity_logs.description, "
            "activity_logs.created_at "
            "FROM activity_logs "
            "JOIN users "
            "ON activity_logs.user_id = users.user_id "
            "ORDER BY activity_logs.created_at DESC";

        if (mysql_query(connection, query) != 0)
        {
            std::cerr << "MySQL error: "
                  << mysql_error(connection)
                  << std::endl;

            return crow::response(
                500,
                "Failed to retrieve activity logs"
            );
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(
                500,
                "Failed to retrieve activity logs"
            );
        }

        crow::json::wvalue response =
            crow::json::wvalue::list();

        MYSQL_ROW row;
        int index = 0;

        while ((row = mysql_fetch_row(result)) != nullptr)
        {
            response[index]["activity_id"] =
                std::stoi(row[0]);

            response[index]["username"] =
                row[1] ? row[1] : "";

            response[index]["book_title"] =
                row[2] ? row[2] : "";

            response[index]["activity_type"] =
                row[3] ? row[3] : "";

            response[index]["description"] =
                row[4] ? row[4] : "";

            response[index]["created_at"] =
                row[5] ? row[5] : "";

            index++;
        }

        mysql_free_result(result);

        return crow::response(200, response);
    });

    // Start Notification Scheduler (end of day)
    std::thread stock_checker(dailyStockCheck);
    stock_checker.detach();

    // Start server
    app.port(18080).multithreaded().run();

    return 0;
}