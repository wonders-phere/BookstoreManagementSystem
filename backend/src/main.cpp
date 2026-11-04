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
#include <regex>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <cctype>
#include <unordered_set>
#include "formatting.h"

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

// RAII Wrapper for prepared statements
struct PreparedStatement
{
    MYSQL_STMT* statement;

    PreparedStatement(MYSQL* connection)
    {
        statement = mysql_stmt_init(connection);
    }

    ~PreparedStatement()
    {
        if (statement)
        {
            mysql_stmt_close(statement);
        }
    }

    bool isValid() const
    {
        return statement != nullptr;
    }

    MYSQL_STMT* get()
    {
        return statement;
    }
};

struct DailySalesItem
{
    int book_id;
    std::string book_title;
    int copies_sold;
    double unit_price;
    double revenue;
};

// checks inventory and saves a report every day
bool generateDailySalesReport(MYSQL* connection)
{
    const char* query =
        "SELECT ti.book_id, "
        "COALESCE(ti.book_title, b.title) AS title, "
        "SUM(ti.quantity) AS copies_sold, "
        "ti.unit_price, "
        "SUM(ti.quantity * ti.unit_price) AS book_revenue "
        "FROM transaction_items AS ti "
        "JOIN transactions AS t "
        "ON ti.transaction_id = t.transaction_id "
        "LEFT JOIN books AS b ON ti.book_id = b.book_id "
        "WHERE t.transaction_date >= CURDATE() "
        "AND t.transaction_date < CURDATE() + INTERVAL 1 DAY "
        "GROUP BY ti.book_id, COALESCE(ti.book_title, b.title), "
        "ti.unit_price "
        "ORDER BY title ASC, ti.unit_price ASC";

    if (mysql_query(connection, query) != 0)
    {
        std::cerr << "Failed to query today's sales: "
                  << mysql_error(connection) << '\n';
        return false;
    }

    MYSQL_RES* result = mysql_store_result(connection);

    if (result == nullptr)
    {
        std::cerr << "Failed to retrieve today's sales: "
                  << mysql_error(connection) << '\n';
        return false;
    }

    std::vector<DailySalesItem> items;
    MYSQL_ROW row;

    while ((row = mysql_fetch_row(result)) != nullptr)
    {
        DailySalesItem item{};

        item.book_id = row[0] ? std::stoi(row[0]) : 0;
        item.book_title = row[1] ? row[1] : "Unknown title";
        item.copies_sold = row[2] ? std::stoi(row[2]) : 0;
        item.unit_price = row[3] ? std::stod(row[3]) : 0.0;
        item.revenue = row[4] ? std::stod(row[4]) : 0.0;

        items.push_back(item);
    }

    mysql_free_result(result);

    // Start the transaction before saving the report.
    if (mysql_query(connection, "START TRANSACTION") != 0)
    {
        std::cerr << "Failed to start report transaction: "
                  << mysql_error(connection) << '\n';
        return false;
    }

    auto rollback = [&connection]()
    {
        mysql_query(connection, "ROLLBACK");
    };

    // Create the report header.
    const char* insert_report_query =
        "INSERT INTO daily_stock_reports "
        "(report_message, report_date) VALUES (?, CURDATE())";

    MYSQL_STMT* report_stmt = mysql_stmt_init(connection);

    if (report_stmt == nullptr)
    {
        rollback();
        return false;
    }

    if (mysql_stmt_prepare(
            report_stmt,
            insert_report_query,
            static_cast<unsigned long>(strlen(insert_report_query))) != 0)
    {
        std::cerr << "Failed to prepare report insertion: "
                  << mysql_stmt_error(report_stmt) << '\n';
        mysql_stmt_close(report_stmt);
        rollback();
        return false;
    }

    std::string report_message = "Daily sales report";
    unsigned long message_length =
        static_cast<unsigned long>(report_message.size());

    MYSQL_BIND report_param[1]{};
    report_param[0].buffer_type = MYSQL_TYPE_STRING;
    report_param[0].buffer = report_message.data();
    report_param[0].buffer_length = message_length;
    report_param[0].length = &message_length;

    if (mysql_stmt_bind_param(report_stmt, report_param) != 0 ||
        mysql_stmt_execute(report_stmt) != 0)
    {
        std::cerr << "Failed to save report: "
                  << mysql_stmt_error(report_stmt) << '\n';
        mysql_stmt_close(report_stmt);
        rollback();
        return false;
    }

    my_ulonglong report_id = mysql_stmt_insert_id(report_stmt);
    mysql_stmt_close(report_stmt);

    // Insert each book's sales figures.
    const char* insert_item_query =
        "INSERT INTO daily_sales_report_items "
        "(report_id, book_id, book_title, copies_sold, unit_price, revenue) "
        "VALUES (?, ?, ?, ?, ?, ?)";

    MYSQL_STMT* item_stmt = mysql_stmt_init(connection);

    if (item_stmt == nullptr)
    {
        rollback();
        return false;
    }

    if (mysql_stmt_prepare(
            item_stmt,
            insert_item_query,
            static_cast<unsigned long>(strlen(insert_item_query))) != 0)
    {
        std::cerr << "Failed to prepare sales item insertion: "
                  << mysql_stmt_error(item_stmt) << '\n';
        mysql_stmt_close(item_stmt);
        rollback();
        return false;
    }

    for (auto& item : items)
    {
        MYSQL_BIND params[6]{};

        int book_id = item.book_id;
        int copies_sold = item.copies_sold;
        unsigned long title_length =
            static_cast<unsigned long>(item.book_title.size());

        params[0].buffer_type = MYSQL_TYPE_LONGLONG;
        params[0].buffer = &report_id;
        params[0].is_unsigned = true;

        params[1].buffer_type = MYSQL_TYPE_LONG;
        params[1].buffer = &book_id;

        params[2].buffer_type = MYSQL_TYPE_STRING;
        params[2].buffer = item.book_title.data();
        params[2].buffer_length = title_length;
        params[2].length = &title_length;

        params[3].buffer_type = MYSQL_TYPE_LONG;
        params[3].buffer = &copies_sold;

        params[4].buffer_type = MYSQL_TYPE_DOUBLE;
        params[4].buffer = &item.unit_price;

        params[5].buffer_type = MYSQL_TYPE_DOUBLE;
        params[5].buffer = &item.revenue;

        if (mysql_stmt_bind_param(item_stmt, params) != 0 ||
            mysql_stmt_execute(item_stmt) != 0)
        {
            std::cerr << "Failed to save sales item: "
                      << mysql_stmt_error(item_stmt) << '\n';
            mysql_stmt_close(item_stmt);
            rollback();
            return false;
        }
    }

    mysql_stmt_close(item_stmt);

    // Create the notification.
    const char* insert_notification_query =
        "INSERT INTO notifications (report_id, message) VALUES (?, ?)";

    MYSQL_STMT* notification_stmt = mysql_stmt_init(connection);

    if (notification_stmt == nullptr)
    {
        rollback();
        return false;
    }

    if (mysql_stmt_prepare(
            notification_stmt,
            insert_notification_query,
            static_cast<unsigned long>(
                strlen(insert_notification_query))) != 0)
    {
        std::cerr << "Failed to prepare notification insertion: "
                  << mysql_stmt_error(notification_stmt) << '\n';
        mysql_stmt_close(notification_stmt);
        rollback();
        return false;
    }

    std::string notification_message =
        "Your daily sales report is ready.";

    unsigned long notification_length =
        static_cast<unsigned long>(notification_message.size());

    MYSQL_BIND notification_params[2]{};

    notification_params[0].buffer_type = MYSQL_TYPE_LONGLONG;
    notification_params[0].buffer = &report_id;
    notification_params[0].is_unsigned = true;

    notification_params[1].buffer_type = MYSQL_TYPE_STRING;
    notification_params[1].buffer = notification_message.data();
    notification_params[1].buffer_length = notification_length;
    notification_params[1].length = &notification_length;

    if (mysql_stmt_bind_param(
            notification_stmt, notification_params) != 0 ||
        mysql_stmt_execute(notification_stmt) != 0)
    {
        std::cerr << "Failed to save notification: "
                  << mysql_stmt_error(notification_stmt) << '\n';
        mysql_stmt_close(notification_stmt);
        rollback();
        return false;
    }

    mysql_stmt_close(notification_stmt);

    // Remove older reports and their linked items/notifications.
    const char* delete_old_reports_query =
        "DELETE FROM daily_stock_reports WHERE report_id <> ?";

    MYSQL_STMT* delete_stmt = mysql_stmt_init(connection);

    if (delete_stmt == nullptr)
    {
        rollback();
        return false;
    }

    if (mysql_stmt_prepare(
            delete_stmt,
            delete_old_reports_query,
            static_cast<unsigned long>(
                strlen(delete_old_reports_query))) != 0)
    {
        std::cerr << "Failed to prepare old-report cleanup: "
                  << mysql_stmt_error(delete_stmt) << '\n';
        mysql_stmt_close(delete_stmt);
        rollback();
        return false;
    }

    MYSQL_BIND delete_param[1]{};
    delete_param[0].buffer_type = MYSQL_TYPE_LONGLONG;
    delete_param[0].buffer = &report_id;
    delete_param[0].is_unsigned = true;

    if (mysql_stmt_bind_param(delete_stmt, delete_param) != 0 ||
        mysql_stmt_execute(delete_stmt) != 0)
    {
        std::cerr << "Failed to remove old reports: "
                  << mysql_stmt_error(delete_stmt) << '\n';
        mysql_stmt_close(delete_stmt);
        rollback();
        return false;
    }

    mysql_stmt_close(delete_stmt);

    if (mysql_query(connection, "COMMIT") != 0)
    {
        std::cerr << "Failed to commit daily sales report: "
                  << mysql_error(connection) << '\n';
        rollback();
        return false;
    }

    return true;
}

// Calls the report function at the configured time and generates the report
void dailyStockCheck()
{
    DatabaseConnection db;

    if (!db.isValid())
    {
        std::cerr
            << "Daily sales checker could not connect to database; retrying\n";

            std::this_thread::sleep_for(std::chrono::minutes(1));
    }

    MYSQL* connection = db.get();

    std::string last_checked_date;

    while (true)
    {
        std::this_thread::sleep_for(std::chrono::minutes(1));

        // Get the current local date and time.
        std::time_t now = std::time(nullptr);
        std::tm local_tm{};

#ifdef _WIN32
        if (localtime_s(&local_tm, &now) != 0)
        {
            std::cerr << "Failed to obtain local time\n";
            continue;
        }
#else
        if (localtime_r(&now, &local_tm) == nullptr)
        {
            std::cerr << "Failed to obtain local time\n";
            continue;
        }
#endif

        char current_time[9];
        char current_date[11];

        std::strftime(
            current_time, sizeof(current_time),
            "%H:%M:%S", &local_tm);

        std::strftime(
            current_date, sizeof(current_date),
            "%Y-%m-%d", &local_tm);

        // Read the configured end-of-day time.
        const char* settings_query =
            "SELECT setting_value FROM settings "
            "WHERE setting_name = 'end_of_day_time'";

        if (mysql_query(connection, settings_query) != 0)
        {
            std::cerr << "Failed to retrieve end-of-day setting\n";
            continue;
        }

        MYSQL_RES* settings_result = mysql_store_result(connection);

        if (settings_result == nullptr)
        {
            std::cerr << "Failed to read end-of-day setting\n";
            continue;
        }

        MYSQL_ROW settings_row = mysql_fetch_row(settings_result);

        if (settings_row == nullptr || settings_row[0] == nullptr)
        {
            std::cerr << "End-of-day setting is missing\n";
            mysql_free_result(settings_result);
            continue;
        }

        std::string end_of_day_time = settings_row[0];

        mysql_free_result(settings_result);

        // Normalize HH:MM to HH:MM:SS if the database stores HH:MM.
        if (end_of_day_time.size() == 5)
        {
            end_of_day_time += ":00";
        }

        // Run once per day after the configured time.
        if (std::string(current_time) >= end_of_day_time &&
            last_checked_date != current_date)
        {
            // Check whether today's report already exists.
            std::string report_check_query =
                "SELECT report_id FROM daily_stock_reports "
                "WHERE DATE(created_at) = '" + std::string(current_date) + "' "
                "LIMIT 1";

            if (mysql_query(connection, report_check_query.c_str()) != 0)
            {
                std::cerr
                    << "Failed to check for today's report: "
                    << mysql_error(connection) << '\n';
                continue;
            }

            MYSQL_RES* report_result = mysql_store_result(connection);

            if (report_result == nullptr)
            {
                std::cerr
                    << "Failed to retrieve report check result: "
                    << mysql_error(connection) << '\n';
                continue;
            }

            MYSQL_ROW report_row = mysql_fetch_row(report_result);

            bool report_exists = (report_row != nullptr);

            mysql_free_result(report_result);

            if (report_exists)
            {
                // A report already exists for today.
                last_checked_date = current_date;

                std::cout
                    << "Today's sales report already exists. Skipping generation.\n";
            }
            else
            {
                if (generateDailySalesReport(connection))
                {
                    last_checked_date = current_date;

                    std::cout
                        << "Daily sales report generated successfully.\n";
                }
                else
                {
                    std::cerr
                        << "Daily report failed; it will be retried\n";
                }
            }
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

    const char* query =
        "SELECT users.user_id, users.role "
        "FROM sessions "
        "JOIN users ON sessions.user_id = users.user_id "
        "WHERE sessions.token = ? "
        "AND users.is_active = TRUE "
        "AND sessions.expires_at > NOW()";

    MYSQL_STMT* statement = mysql_stmt_init(connection);

    if (statement == nullptr)
    {
        return false;
    }

    if (mysql_stmt_prepare(
            statement, query,
            static_cast<unsigned long>(strlen(query))) != 0)
    {
        mysql_stmt_close(statement);
        return false;
    }

    MYSQL_BIND input_bind[1]{};
    unsigned long token_length =
        static_cast<unsigned long>(token.length());

    input_bind[0].buffer_type = MYSQL_TYPE_STRING;
    input_bind[0].buffer = const_cast<char*>(token.data());
    input_bind[0].buffer_length = token_length;
    input_bind[0].length = &token_length;

    if (mysql_stmt_bind_param(statement, input_bind) != 0 ||
        mysql_stmt_execute(statement) != 0)
    {
        mysql_stmt_close(statement);
        return false;
    }

    MYSQL_BIND output_bind[2]{};

    int retrieved_user_id = 0;
    char retrieved_role[32]{};
    unsigned long role_length = 0;

    output_bind[0].buffer_type = MYSQL_TYPE_LONG;
    output_bind[0].buffer = &retrieved_user_id;

    output_bind[1].buffer_type = MYSQL_TYPE_STRING;
    output_bind[1].buffer = retrieved_role;
    output_bind[1].buffer_length = sizeof(retrieved_role) - 1;
    output_bind[1].length = &role_length;

    if (mysql_stmt_bind_result(statement, output_bind) != 0)
    {
        mysql_stmt_close(statement);
        return false;
    }

    int fetch_result = mysql_stmt_fetch(statement);

    if (fetch_result != 0)
    {
        mysql_stmt_close(statement);
        return false;
    }

    if (role_length >= sizeof(retrieved_role))
    {
        mysql_stmt_close(statement);
        return false;
    }

    retrieved_role[role_length] = '\0';

    user_id = retrieved_user_id;
    role = retrieved_role;

    mysql_stmt_close(statement);
    return true;
}

// Invalidate Session Helper Function
bool invalidateSession(MYSQL* connection, const std::string& token)
{
    const char* query =
        "DELETE FROM sessions WHERE token = ?";

    MYSQL_STMT* statement = mysql_stmt_init(connection);

    if (statement == nullptr)
        return false;

    if (mysql_stmt_prepare(
            statement, query,
            static_cast<unsigned long>(strlen(query))) != 0)
    {
        mysql_stmt_close(statement);
        return false;
    }

    MYSQL_BIND input_bind[1]{};

    unsigned long token_length =
        static_cast<unsigned long>(token.length());

    input_bind[0].buffer_type = MYSQL_TYPE_STRING;
    input_bind[0].buffer = const_cast<char*>(token.data());
    input_bind[0].buffer_length = token_length;
    input_bind[0].length = &token_length;

    if (mysql_stmt_bind_param(statement, input_bind) != 0 ||
        mysql_stmt_execute(statement) != 0)
    {
        mysql_stmt_close(statement);
        return false;
    }

    bool deleted = mysql_stmt_affected_rows(statement) == 1;

    mysql_stmt_close(statement);
    return deleted;
}

// Checks if users must change password
bool mustChangePassword(MYSQL* connection, int user_id)
{
    const char* query =
        "SELECT must_change_password FROM users WHERE user_id = ?";

    MYSQL_STMT* statement = mysql_stmt_init(connection);

    if (statement == nullptr)
    {
        return true;
    }

    if (mysql_stmt_prepare(
            statement, query,
            static_cast<unsigned long>(strlen(query))) != 0)
    {
        mysql_stmt_close(statement);
        return true;
    }

    MYSQL_BIND input_bind[1]{};
    input_bind[0].buffer_type = MYSQL_TYPE_LONG;
    input_bind[0].buffer = &user_id;

    if (mysql_stmt_bind_param(statement, input_bind) != 0 ||
        mysql_stmt_execute(statement) != 0)
    {
        mysql_stmt_close(statement);
        return true;
    }

    signed char change_required = 1;

    MYSQL_BIND output_bind[1]{};
    output_bind[0].buffer_type = MYSQL_TYPE_TINY;
    output_bind[0].buffer = &change_required;
    output_bind[0].is_unsigned = 0;

    if (mysql_stmt_bind_result(statement, output_bind) != 0)
    {
        mysql_stmt_close(statement);
        return true;
    }

    int fetch_result = mysql_stmt_fetch(statement);

    mysql_stmt_close(statement);

    if (fetch_result != 0)
    {
        return true;
    }

    return change_required != 0;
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

// Group/multiple sale log
bool logSaleActivity(
    MYSQL* connection,
    int user_id,
    unsigned long long transaction_id,
    const std::string& description)
{
    const char* query =
        "INSERT INTO activity_logs "
        "(user_id, transaction_id, activity_type, description) "
        "VALUES (?, ?, ?, ?)";

    MYSQL_STMT* statement = mysql_stmt_init(connection);

    if (statement == nullptr)
        return false;

    if (mysql_stmt_prepare(
            statement, query, strlen(query)) != 0)
    {
        std::cerr << mysql_stmt_error(statement) << std::endl;
        mysql_stmt_close(statement);
        return false;
    }

    std::string activity_type = "SALE_COMPLETED";

    MYSQL_BIND parameters[4];
    memset(parameters, 0, sizeof(parameters));

    parameters[0].buffer_type = MYSQL_TYPE_LONG;
    parameters[0].buffer = &user_id;

    parameters[1].buffer_type = MYSQL_TYPE_LONGLONG;
    parameters[1].buffer = &transaction_id;
    parameters[1].is_unsigned = true;

    parameters[2].buffer_type = MYSQL_TYPE_STRING;
    parameters[2].buffer = activity_type.data();
    parameters[2].buffer_length = activity_type.length();

    parameters[3].buffer_type = MYSQL_TYPE_STRING;
    parameters[3].buffer =
        const_cast<char*>(description.c_str());
    parameters[3].buffer_length = description.length();

    bool success =
        mysql_stmt_bind_param(statement, parameters) == 0 &&
        mysql_stmt_execute(statement) == 0;

    if (!success)
    {
        std::cerr << mysql_stmt_error(statement) << std::endl;
    }

    mysql_stmt_close(statement);
    return success;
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

// Formatting Functions
std::string toLowerCase(const std::string& text)
{
    std::string result = text;

    std::transform(
        result.begin(),
        result.end(),
        result.begin(),
        [](unsigned char character)
        {
            return static_cast<char>(std::tolower(character));
        }
    );

    return result;
}


std::string capitalizeWord(const std::string& word)
{
    std::string result = toLowerCase(word);

    bool capitalizeNext = true;

    for (char& character : result)
    {
        unsigned char ch = static_cast<unsigned char>(character);

        if (std::isalnum(ch))
        {
            if (capitalizeNext)
            {
                character = static_cast<char>(std::toupper(ch));
            }

            capitalizeNext = false;
        }
        else
        {
            capitalizeNext = true;
        }
    }

    return result;
}


std::string formatBookTitle(const std::string& title)
{
    static const std::unordered_set<std::string> minorWords = {
        "a", "an", "and", "as", "at", "but",
        "by", "for", "from", "in", "into",
        "nor", "of", "on", "onto", "or",
        "over", "per", "the", "to", "up",
        "via", "with"
    };

    std::istringstream stream(title);

    std::vector<std::string> words;
    std::string word;

    while (stream >> word)
    {
        words.push_back(word);
    }

    for (size_t i = 0; i < words.size(); ++i)
    {
        std::string lowerWord = toLowerCase(words[i]);

        if (i != 0 &&
            i != words.size() - 1 &&
            minorWords.count(lowerWord))
        {
            words[i] = lowerWord;
        }
        else
        {
            words[i] = capitalizeWord(words[i]);
        }
    }

    std::string result;

    for (const auto& item : words)
    {
        if (!result.empty())
        {
            result += " ";
        }

        result += item;
    }

    return result;
}


std::string formatAuthorName(const std::string& author)
{
    std::istringstream stream(author);

    std::vector<std::string> words;
    std::string word;

    while (stream >> word)
    {
        words.push_back(capitalizeWord(word));
    }

    std::string result;

    for (const auto& item : words)
    {
        if (!result.empty())
        {
            result += " ";
        }

        result += item;
    }

    return result;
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

    // Trash Endpoint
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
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

        crow::json::wvalue deleted_books =
            crow::json::wvalue::list();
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

    // Trash Restore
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin" &&
            role != "cashier" &&
            role != "storekeeper")
            {
                return crow::response(403, "Access denied");
            }
        if (mysql_query(
            connection,
            "SELECT book_id, title, author, isbn, category, price, cost_price, quantity, minimum_stock "
            "FROM books "
            "WHERE is_deleted = FALSE "
            "ORDER BY title ASC") != 0
        )
            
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
            books[index]["cost_price"] = std::stod(row[6]);
            books[index]["quantity"] = std::stoi(row[7]);
            books[index]["minimum_stock"] = std::stoi(row[8]);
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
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

        // Format before saving
        title = Formatting::formatBookTitle(title);
        author = Formatting::formatAuthorName(author);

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

        // Validate cost_price
        if (!body.has("cost_price") ||
            (body["cost_price"].t() != crow::json::type::Number))
        {
            return crow::response(
                400,
                "Cost price is required and must be a valid number"
            );
        }

        double cost_price = body["cost_price"].d();

        if (!std::isfinite(cost_price) || cost_price < 0)
        {
            return crow::response(
                400,
                "Cost price must be a valid non-negative amount"
            );
        }

        double price = body["price"].d();
        int quantity = body["quantity"].i();
        int minimum_stock = body["minimum_stock"].i();

        std::string query =
            "INSERT INTO books "
            "(title, author, isbn, category, price, cost_price, quantity, minimum_stock) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?)"; // Placeholders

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

        bind[5].buffer_type = MYSQL_TYPE_DOUBLE;
        bind[5].buffer = &cost_price;

        bind[6].buffer_type = MYSQL_TYPE_LONG;
        bind[6].buffer = &quantity;

        bind[7].buffer_type = MYSQL_TYPE_LONG;
        bind[7].buffer = &minimum_stock;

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

    // Edit Book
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin" &&
            role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }

        // Retrieve existing details
        std::string select_query =
            "SELECT title, author, isbn, category, price, cost_price, quantity, minimum_stock "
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

        MYSQL_ROW existing_row = mysql_fetch_row(existing_result);

        if (existing_row == nullptr)
        {
            mysql_free_result(existing_result);

            return crow::response(
            404,
            "Book not found"
        );
        }

        // Store the values
        std::string old_title = existing_row[0];

        std::string old_author = existing_row[1];

        std::string old_isbn =
            existing_row[2] == nullptr
            ? ""
            : existing_row[2];

        std::string old_category =
            existing_row[3] == nullptr
            ? ""
            : existing_row[3];

        double old_price = std::stod(existing_row[4]);
        double old_cost_price = std::stod(existing_row[5]);
        int old_quantity = std::stoi(existing_row[6]);
        int old_minimum_stock = std::stoi(existing_row[7]);

        mysql_free_result(existing_result);

        auto body = crow::json::load(req.body);

        if (!body)
        {
            return crow::response(400, "Invalid JSON");
        }

        // Validate cost_price
        if (!body.has("cost_price") ||
            body["cost_price"].t() != crow::json::type::Number)
        {
            return crow::response(
                400,
                "Cost price is required and must be a valid number"
            );
        }

        double cost_price = body["cost_price"].d();

        if (!std::isfinite(cost_price) || cost_price < 0)
        {
            return crow::response(
                400,
                "Cost price must be a valid non-negative amount"
            );
        }

        // Retrieve submitted values
        std::string title = body["title"].s();
        std::string author = body["author"].s();
        std::string isbn = body["isbn"].s();
        std::string category = body["category"].s();

        double price = body["price"].d();
        int quantity = body["quantity"].i();
        int minimum_stock = body["minimum_stock"].i();

        // Format before saving
        title = Formatting::formatBookTitle(title);
        author = Formatting::formatAuthorName(author);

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

        if (old_cost_price != cost_price)
        {
            changes +=
            "cost price: " +
            formatPrice(old_cost_price) +
            " -> " +
            formatPrice(cost_price) +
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

            int fetch_result = mysql_stmt_fetch(duplicate_stmt);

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
            "price = ?, "
            "cost_price = ?, "
            "quantity = ?, "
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

        // Bind the 9 values to the 9 placeholders
        MYSQL_BIND bind[9];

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

        bind[5].buffer_type = MYSQL_TYPE_DOUBLE;
        bind[5].buffer = &cost_price;

        bind[6].buffer_type = MYSQL_TYPE_LONG;
        bind[6].buffer = &quantity;

        bind[7].buffer_type = MYSQL_TYPE_LONG;
        bind[7].buffer = &minimum_stock;

        bind[8].buffer_type = MYSQL_TYPE_LONG;
        bind[8].buffer = &book_id;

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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

        MYSQL_STMT* stmt = mysql_stmt_init(connection);

        if (stmt == nullptr)
        {
            return crow::response(500, "Failed to prepare database statement");
        }

        const char* query =
            "SELECT setting_value FROM settings "
            "WHERE setting_name = 'end_of_day_time'";

        if (mysql_stmt_prepare(stmt, query, strlen(query)) != 0)
        {
            std::cerr << "GET setting prepare failed: "
              << mysql_stmt_error(stmt) << '\n';
            mysql_stmt_close(stmt);
            return crow::response(500, "Failed to prepare setting query");
        }

        MYSQL_BIND result_bind[1]{};
        char time_buffer[16]{};
        unsigned long time_length = 0;
        my_bool is_null = 0;

        result_bind[0].buffer_type = MYSQL_TYPE_STRING;
        result_bind[0].buffer = time_buffer;
        result_bind[0].buffer_length = sizeof(time_buffer);
        result_bind[0].length = &time_length;
        result_bind[0].is_null = &is_null;

        if (mysql_stmt_execute(stmt) != 0)
        {
            std::cerr << "GET setting execute failed: "
              << mysql_stmt_error(stmt) << '\n';
            mysql_stmt_close(stmt);
            return crow::response(500, "Failed to execute setting query");
        }
        
        if (mysql_stmt_bind_result(stmt, result_bind) != 0)
        {
            std::cerr << "GET setting bind result failed: "
              << mysql_stmt_error(stmt) << '\n';
            mysql_stmt_close(stmt);
            return crow::response(500, "Failed to bind setting result");
        }

        int fetch_status = mysql_stmt_fetch(stmt);

        if (fetch_status == MYSQL_NO_DATA)
        {
            mysql_stmt_close(stmt);
            return crow::response(404, "End-of-day time not found");
        }

        if (fetch_status != 0)
        {
            std::cerr << "GET setting fetch failed: "
              << mysql_stmt_error(stmt)
              << " (code " << fetch_status << ")\n";
            mysql_stmt_close(stmt);
            return crow::response(500, "Failed to fetch setting");
        }

        if (is_null)
        {
            mysql_stmt_close(stmt);
            return crow::response(404, "End-of-day time is NULL");
        }

        std::string saved_time(time_buffer, time_length);
        mysql_stmt_close(stmt);

        // Return HH:MM to match the HTML time input.
        if (saved_time.size() >= 5)
        {
            saved_time = saved_time.substr(0, 5);
        }

        crow::json::wvalue response;
        response["end_of_day_time"] = saved_time;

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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

        auto body = crow::json::load(req.body);

        if (!body || !body.has("time") ||
            body["time"].t() != crow::json::type::String)
        {
            return crow::response(400, "A valid time is required");
        }

        std::string time = body["time"].s();

        // Require HH:MM format.
        if (!std::regex_match(time, std::regex(R"(^([01]\d|2[0-3]):[0-5]\d$)")))
        {
            return crow::response(400, "Time must be in HH:MM format");
        }

        // Normalize to HH:MM:SS for the scheduler.
        std::string normalized_time = time + ":00";

        MYSQL_STMT* stmt = mysql_stmt_init(connection);

        if (stmt == nullptr)
        {
            return crow::response(500, "Failed to prepare database statement");
        }

        const char* query =
            "UPDATE settings SET setting_value = ? "
            "WHERE setting_name = 'end_of_day_time'";

        if (mysql_stmt_prepare(stmt, query, strlen(query)) != 0)
        {
            mysql_stmt_close(stmt);
            return crow::response(500, "Failed to prepare settings update");
        }

        MYSQL_BIND param[1]{};
        param[0].buffer_type = MYSQL_TYPE_STRING;
        param[0].buffer = normalized_time.data();
        param[0].buffer_length =
            static_cast<unsigned long>(normalized_time.size());

        if (mysql_stmt_bind_param(stmt, param) != 0 ||
            mysql_stmt_execute(stmt) != 0)
        {
            mysql_stmt_close(stmt);
            return crow::response(500, "Failed to update end-of-day time");
        }

        my_ulonglong affected_rows = mysql_stmt_affected_rows(stmt);
        mysql_stmt_close(stmt);

        if (affected_rows == 0)
        {
            return crow::response(
                404,
                "Setting not found or the time is unchanged"
            );
        }

        return crow::response(200, "End-of-day time updated successfully");
    });

    // Low-stock check -- finds books currently at/below minimum stock.
    CROW_ROUTE(app, "/stock-check")([](const crow::request& req)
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin" && role != "storekeeper" && role != "cashier")
        {
            return crow::response(403, "Access denied");
        }
        if (mysql_query(connection,
            "SELECT COUNT(*) FROM books "
            "WHERE quantity <= minimum_stock "
            "AND is_deleted = FALSE") != 0)
        {
            return crow::response(500, "Failed to check stock");
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(500, "Failed to retrieve stock data");
        }

        MYSQL_ROW row = mysql_fetch_row(result);
        int low_stock_count = row ? std::stoi(row[0]) : 0;

        mysql_free_result(result);

        crow::json::wvalue response;
        response["low_stock_count"] = low_stock_count;

        return crow::response(response);
    });

    // Generate a current stock report
    CROW_ROUTE(app, "/stock-report")([](const crow::request& req)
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin" && role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }

        const char* query =
            "SELECT book_id, title, quantity, minimum_stock, "
            "CASE WHEN quantity <= 0 THEN 'Out of stock' "
            "ELSE 'Low stock' END AS stock_status "
            "FROM books "
            "WHERE (quantity <= 0 OR quantity <= minimum_stock) "
            "AND is_deleted = FALSE "
            "ORDER BY quantity ASC, title ASC";

        if (mysql_query(connection, query) != 0)
        {
            return crow::response(500, "Failed to generate stock report");
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(500, "Failed to retrieve stock report");
        }

        crow::json::wvalue report;
        report["title"] = "Stock Status Report";

        int index = 0;
        MYSQL_ROW row;

        while ((row = mysql_fetch_row(result)) != nullptr)
        {
            report["books"][index]["book_id"] = std::stoi(row[0]);
            report["books"][index]["title"] = row[1] ? row[1] : "";
            report["books"][index]["quantity"] = std::stoi(row[2]);
            report["books"][index]["minimum_stock"] = std::stoi(row[3]);
            report["books"][index]["status"] = row[4] ? row[4] : "";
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "cashier")
        {
            return crow::response(403, "Access denied");
        }

        // Retrieve the latest report.
        const char* report_query =
            "SELECT report_id, report_date, created_at "
            "FROM daily_stock_reports "
            "ORDER BY created_at DESC, report_id DESC "
            "LIMIT 1";

        if (mysql_query(connection, report_query) != 0)
        {
            std::cerr << "Failed to retrieve daily sales report: "
                    << mysql_error(connection) << '\n';
            return crow::response(500, "Failed to retrieve daily sales report");
        }

        MYSQL_RES* report_result = mysql_store_result(connection);

        if (report_result == nullptr)
        {
            return crow::response(500, "Failed to retrieve report data");
        }

        MYSQL_ROW report_row = mysql_fetch_row(report_result);

        if (report_row == nullptr)
        {
            mysql_free_result(report_result);

            crow::json::wvalue response;
            response["message"] = "No daily sales report is available yet.";

            return crow::response(response);
        }

        int report_id = std::stoi(report_row[0]);

        crow::json::wvalue response;

        response["report_id"] = report_id;
        response["report_date"] = report_row[1] ? report_row[1] : "";
        response["created_at"] = report_row[2] ? report_row[2] : "";

        mysql_free_result(report_result);

        // Retrieve the individual book sales rows.
        const char* items_query =
            "SELECT book_id, book_title, copies_sold, unit_price, revenue "
            "FROM daily_sales_report_items "
            "WHERE report_id = ? "
            "ORDER BY book_title ASC, unit_price ASC";

        MYSQL_STMT* item_stmt = mysql_stmt_init(connection);

        if (item_stmt == nullptr)
        {
            return crow::response(500, "Failed to initialize report items query");
        }

        if (mysql_stmt_prepare(
                item_stmt,
                items_query,
                static_cast<unsigned long>(strlen(items_query))) != 0)
        {
            std::cerr << "Failed to prepare report items query: "
                    << mysql_stmt_error(item_stmt) << '\n';
            mysql_stmt_close(item_stmt);
            return crow::response(500, "Failed to prepare report items query");
        }

        MYSQL_BIND input_param[1]{};

        input_param[0].buffer_type = MYSQL_TYPE_LONG;
        input_param[0].buffer = &report_id;

        if (mysql_stmt_bind_param(item_stmt, input_param) != 0 ||
            mysql_stmt_execute(item_stmt) != 0)
        {
            std::cerr << "Failed to retrieve report items: "
                    << mysql_stmt_error(item_stmt) << '\n';
            mysql_stmt_close(item_stmt);
            return crow::response(500, "Failed to retrieve report items");
        }

        MYSQL_BIND output[5]{};

        int book_id = 0;
        int copies_sold = 0;
        double unit_price = 0.0;
        double revenue = 0.0;

        char book_title[256]{};

        unsigned long title_length = 0;
        my_bool title_is_null = 0;

        output[0].buffer_type = MYSQL_TYPE_LONG;
        output[0].buffer = &book_id;

        output[1].buffer_type = MYSQL_TYPE_STRING;
        output[1].buffer = book_title;
        output[1].buffer_length = sizeof(book_title);
        output[1].length = &title_length;
        output[1].is_null = &title_is_null;

        output[2].buffer_type = MYSQL_TYPE_LONG;
        output[2].buffer = &copies_sold;

        output[3].buffer_type = MYSQL_TYPE_DOUBLE;
        output[3].buffer = &unit_price;

        output[4].buffer_type = MYSQL_TYPE_DOUBLE;
        output[4].buffer = &revenue;

        if (mysql_stmt_bind_result(item_stmt, output) != 0)
        {
            std::cerr << "Failed to bind report item results: "
                    << mysql_stmt_error(item_stmt) << '\n';
            mysql_stmt_close(item_stmt);
            return crow::response(500, "Failed to bind report item results");
        }

        crow::json::wvalue items;

        int index = 0;
        int total_copies = 0;
        double total_revenue = 0.0;

        int fetch_status;

        while ((fetch_status = mysql_stmt_fetch(item_stmt)) == 0 ||
               fetch_status == MYSQL_DATA_TRUNCATED)
        {
            items[index]["book_id"] = book_id;

            items[index]["book_title"] =
                title_is_null ? "Unknown title" :
                std::string(book_title, title_length);

            items[index]["copies_sold"] = copies_sold;
            items[index]["unit_price"] = unit_price;
            items[index]["revenue"] = revenue;

            total_copies += copies_sold;
            total_revenue += revenue;

            index++;
        }

        if (fetch_status != MYSQL_NO_DATA)
        {
            std::cerr << "Failed while fetching report items: "
                    << mysql_stmt_error(item_stmt) << '\n';
            mysql_stmt_close(item_stmt);
            return crow::response(500, "Failed to read report items");
        }

        mysql_stmt_close(item_stmt);

        response["items"] = std::move(items);
        response["total_copies"] = total_copies;
        response["total_revenue"] = total_revenue;

        return crow::response(response);
    });

    // Sales Summary Report
    CROW_ROUTE(app, "/reports/sales-summary").methods(crow::HTTPMethod::GET)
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

        // Read optional date filters.
        char* start_date_param = req.url_params.get("start_date");
        char* end_date_param = req.url_params.get("end_date");

        std::string start_date = start_date_param ? start_date_param : "";

        std::string end_date = end_date_param ? end_date_param : "";

        auto is_valid_date = [](const std::string& date) -> bool
        {
            if (date.size() != 10 ||
                date[4] != '-' ||
                date[7] != '-')
            {
                return false;
            }

            for (int i = 0; i < 10; ++i)
            {
                if (i == 4 || i == 7)
                    continue;

                if (!std::isdigit(
                    static_cast<unsigned char>(date[i])))
                {
                    return false;
                }
            }

            int year = std::stoi(date.substr(0, 4));
            int month = std::stoi(date.substr(5, 2));
            int day = std::stoi(date.substr(8, 2));

            if (year < 1000 || year > 9999 ||
                month < 1 || month > 12)
            {
                return false;
            }

            const int days_in_month[] =
            {
                31, 28, 31, 30, 31, 30,
                31, 31, 30, 31, 30, 31
            };

            int max_day = days_in_month[month - 1];

            bool leap_year =
                (year % 400 == 0) ||
                (year % 4 == 0 && year % 100 != 0);

            if (month == 2 && leap_year)
                max_day = 29;

                return day >= 1 && day <= max_day;
        };

        if ((!start_date.empty() && !is_valid_date(start_date)) ||
            (!end_date.empty() && !is_valid_date(end_date)))
        {
            return crow::response(
                400,
                "Dates must be valid and use YYYY-MM-DD"
            );
        }

        if (!start_date.empty() &&
            !end_date.empty() &&
            start_date > end_date)
        {
            return crow::response(
                400,
                "start_date cannot be after end_date"
            );
        }

        std::string date_filter;

        if (!start_date.empty())
        {
            date_filter +=
                " AND t.transaction_date >= '" +
                start_date + " 00:00:00'";
        }

        if (!end_date.empty())
        {
            date_filter +=
                " AND t.transaction_date < DATE_ADD('" +
                end_date + "', INTERVAL 1 DAY)";
        }

            // Generate sales summary
            std::string summary_query =
                "SELECT "
                "COALESCE(SUM(ti.quantity * ti.unit_price), 0), "
                "COALESCE(SUM(ti.quantity * (ti.unit_price - ti.cost_price)), 0) "
                "FROM transaction_items ti "
                "JOIN transactions t "
                "ON t.transaction_id = ti.transaction_id "
                "WHERE 1 = 1" +
                date_filter;

        if (mysql_query(connection, summary_query.c_str()) != 0)
        {
            return crow::response(500, "Failed to generate sales summary");
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(500, "Failed to retrieve sales summary");
        }

        MYSQL_ROW row = mysql_fetch_row(result);

        crow::json::wvalue report;

        report["total_revenue"] =
            row && row[0] ? std::stod(row[0]) : 0.0;

        report["gross_profit"] =
            row && row[1] ? std::stod(row[1]) : 0.0;

        mysql_free_result(result);

        // Return daily revenue and gross profit for charting.
        std::string daily_query =
            "SELECT "
            "DATE(t.transaction_date), "
            "COALESCE(SUM(ti.quantity * ti.unit_price), 0), "
            "COALESCE(SUM(ti.quantity * (ti.unit_price - ti.cost_price)), 0) "
            "FROM transaction_items ti "
            "JOIN transactions t "
            "ON t.transaction_id = ti.transaction_id "
            "WHERE 1 = 1" +
            date_filter +
            " GROUP BY DATE(t.transaction_date) "
            "ORDER BY DATE(t.transaction_date) ASC";

        if (mysql_query(connection, daily_query.c_str()) != 0)
        {
            return crow::response(500, "Failed to generate daily sales data");
        }

        result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(500, "Failed to retrieve daily sales data");
        }

        crow::json::wvalue daily_sales;
        int index = 0;

        while ((row = mysql_fetch_row(result)) != nullptr)
        {
            daily_sales[index]["date"] = row[0] ? row[0] : "";

            daily_sales[index]["revenue"] =
                row[1] ? std::stod(row[1]) : 0.0;

            daily_sales[index]["gross_profit"] =
                row[2] ? std::stod(row[2]) : 0.0;

            ++index;
        }

        mysql_free_result(result);

        report["daily_sales"] = std::move(daily_sales);

        return crow::response(report);
    });

    // Best selling books by Category
    CROW_ROUTE(app, "/reports/best-sellers/categories").methods(crow::HTTPMethod::GET)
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

        // Read optional filters.
        char* start_date_param = req.url_params.get("start_date");
        char* end_date_param = req.url_params.get("end_date");
        char* sort_param = req.url_params.get("sort_by");

        std::string start_date = start_date_param ? start_date_param : "";

        std::string end_date = end_date_param ? end_date_param : "";

        std::string sort_by = sort_param ? sort_param : "quantity";

        // Validate dates, including actual calendar days.
        auto is_valid_date = [](const std::string& date) -> bool
        {
            if (date.size() != 10 ||
                date[4] != '-' ||
                date[7] != '-')
            {
                return false;
            }

            for (int i = 0; i < 10; ++i)
            {
                if (i == 4 || i == 7)
                    continue;

                if (!std::isdigit(
                    static_cast<unsigned char>(date[i])))
                {
                    return false;
                }
            }

            int year = std::stoi(date.substr(0, 4));
            int month = std::stoi(date.substr(5, 2));
            int day = std::stoi(date.substr(8, 2));

            if (year < 1000 || year > 9999 ||
                month < 1 || month > 12)
            {
                return false;
            }

            const int days_in_month[] =
            {
                31, 28, 31, 30, 31, 30,
                31, 31, 30, 31, 30, 31
            };

            int max_day = days_in_month[month - 1];

            bool leap_year =
                (year % 400 == 0) ||
                (year % 4 == 0 && year % 100 != 0);

            if (month == 2 && leap_year)
            {
                max_day = 29;
            }

            return day >= 1 && day <= max_day;
        };

        if ((!start_date.empty() && !is_valid_date(start_date)) ||
            (!end_date.empty() && !is_valid_date(end_date)))
        {
            return crow::response(
                400,
                "Dates must be valid and use YYYY-MM-DD"
            );
        }

        if (!start_date.empty() &&
            !end_date.empty() &&
            start_date > end_date)
        {
            return crow::response(
                400,
                "start_date cannot be after end_date"
            );
        }

        // Accept only supported sorting options.
        if (sort_by != "quantity" &&
            sort_by != "revenue" &&
            sort_by != "profit")
        {
            return crow::response(
                400,
                "sort_by must be quantity, revenue, or profit"
            );
        }

        // Construct the date filter.
        std::string date_filter;

        if (!start_date.empty())
        {
            date_filter +=
                " AND t.transaction_date >= '" +
                start_date + " 00:00:00'";
        }

        if (!end_date.empty())
        {
            date_filter +=
                " AND t.transaction_date < DATE_ADD('" +
                end_date + "', INTERVAL 1 DAY)";
        }

        // Group missing or blank categories together.
        const std::string category_expression =
            "COALESCE(NULLIF(TRIM(b.category), ''), 'Uncategorized')";

        std::string order_by;

        if (sort_by == "revenue")
        {
            order_by =
                "SUM(ti.quantity * ti.unit_price) DESC, " +
                category_expression + " ASC";
        }
        else if (sort_by == "profit")
        {
            order_by =
                "SUM(CASE "
                "WHEN ti.cost_price IS NOT NULL "
                "THEN ti.quantity * (ti.unit_price - ti.cost_price) "
                "ELSE 0 END) DESC, " +
                category_expression + " ASC";
        }
        else
        {
            order_by =
                "SUM(ti.quantity) DESC, " +
                category_expression + " ASC";
        }

        std::string query =
            "SELECT " + category_expression + ", "
            "COALESCE(SUM(ti.quantity), 0), "
            "COALESCE(SUM(ti.quantity * ti.unit_price), 0), "
            "COALESCE(SUM("
                "CASE WHEN ti.cost_price IS NOT NULL "
                "THEN ti.quantity * (ti.unit_price - ti.cost_price) "
                "ELSE 0 END"
            "), 0), "
            "COALESCE(SUM("
                "CASE WHEN ti.cost_price IS NULL "
                "THEN ti.quantity ELSE 0 END"
            "), 0) "
            "FROM transaction_items ti "
            "JOIN transactions t "
            "ON t.transaction_id = ti.transaction_id "
            "JOIN books b "
            "ON b.book_id = ti.book_id "
            "WHERE b.is_deleted = FALSE" +
            date_filter +
            " GROUP BY " + category_expression +
            " ORDER BY " + order_by;

        if (mysql_query(connection, query.c_str()) != 0)
        {
            std::cerr << "Category sales report SQL error: "
              << mysql_error(connection) << std::endl;

            return crow::response(
                500,
                "Failed to generate category sales report"
            );
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(
                500,
                "Failed to retrieve category sales report"
            );
        }

        crow::json::wvalue report;
        crow::json::wvalue categories;

        int index = 0;
        MYSQL_ROW row;

        while ((row = mysql_fetch_row(result)) != nullptr)
        {
            categories[index]["category"] =
                row[0] ? row[0] : "Uncategorized";

            categories[index]["copies_sold"] =
                row[1] ? std::stoi(row[1]) : 0;

            categories[index]["total_revenue"] =
                row[2] ? std::stod(row[2]) : 0.0;

            categories[index]["gross_profit"] =
                row[3] ? std::stod(row[3]) : 0.0;

            categories[index]["copies_with_unknown_cost"] =
                row[4] ? std::stoi(row[4]) : 0;

            ++index;
        }

        mysql_free_result(result);

        report["sort_by"] = sort_by;
        report["categories"] = std::move(categories);

        return crow::response(report);
    });

    // Best Selling books by Books
    CROW_ROUTE(app, "/reports/best-sellers/books").methods(crow::HTTPMethod::GET)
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

        // Read query parameters.
        char* category_param = req.url_params.get("category");
        char* start_date_param = req.url_params.get("start_date");
        char* end_date_param = req.url_params.get("end_date");
        char* sort_param = req.url_params.get("sort_by");
        char* limit_param = req.url_params.get("limit");

        std::string category = category_param ? category_param : "";
        std::string start_date = start_date_param ? start_date_param : "";
        std::string end_date = end_date_param ? end_date_param : "";
        std::string sort_by = sort_param ? sort_param : "quantity";
        int limit = 10;

        if (limit_param != nullptr)
        {
            try
            {
                std::size_t pos = 0;
                int parsed_limit = std::stoi(limit_param, &pos);

                if (pos != std::string(limit_param).size() ||
                    parsed_limit < 1 ||
                    parsed_limit > 100)
                {
                    return crow::response(
                        400,
                        "limit must be an integer between 1 and 100"
                    );
                }

                limit = parsed_limit;
            }
            catch (const std::exception&)
            {
                return crow::response(
                    400,
                    "limit must be an integer between 1 and 100"
                );
            }
        }

        if (sort_by != "quantity" &&
            sort_by != "revenue" &&
            sort_by != "profit")
        {
            return crow::response(
            400,
            "sort_by must be quantity, revenue or profit"
            );
        }

        // Validate dates.
        auto is_valid_date = [](const std::string& date) -> bool
        {
            if (date.size() != 10 ||
                date[4] != '-' ||
                date[7] != '-')
            {
                return false;
            }

            for (int i = 0; i < 10; ++i)
            {
                if (i == 4 || i == 7)
                    continue;

                if (!std::isdigit(
                    static_cast<unsigned char>(date[i])))
                {
                    return false;
                }
            }

            int year = std::stoi(date.substr(0, 4));
            int month = std::stoi(date.substr(5, 2));
            int day = std::stoi(date.substr(8, 2));

            if (year < 1000 || year > 9999 ||
                month < 1 || month > 12)
            {
                return false;
            }

            const int days_in_month[] =
            {
                31, 28, 31, 30, 31, 30,
                31, 31, 30, 31, 30, 31
            };

            int max_day = days_in_month[month - 1];

            bool leap_year =
                (year % 400 == 0) ||
                (year % 4 == 0 && year % 100 != 0);

            if (month == 2 && leap_year)
            {
                max_day = 29;
            }

            return day >= 1 && day <= max_day;
        };

        if ((!start_date.empty() && !is_valid_date(start_date)) ||
            (!end_date.empty() && !is_valid_date(end_date)))
        {
            return crow::response(
                400,
                "Dates must be valid and use YYYY-MM-DD"
            );
        }

        if (!start_date.empty() &&
            !end_date.empty() &&
            start_date > end_date)
        {
            return crow::response(
                400,
                "start_date cannot be after end_date"
            );
        }

        // Build the date filter.
        std::string date_filter;

        if (!start_date.empty())
        {
            date_filter +=
                " AND t.transaction_date >= '" +
                start_date + " 00:00:00'";
        }

        if (!end_date.empty())
        {
            date_filter +=
                " AND t.transaction_date < DATE_ADD('" +
                end_date + "', INTERVAL 1 DAY)";
        }

        // Escape the category using the active MySQL connection.
        std::string escaped_category(category.size() * 2 + 1, '\0');

        unsigned long escaped_length = mysql_real_escape_string(
            connection,
            escaped_category.data(),
            category.c_str(),
            static_cast<unsigned long>(category.length())
        );

        escaped_category.resize(escaped_length);

        // Choose the sort expression.
        std::string order_by;

        if (sort_by == "revenue")
        {
            order_by = "total_revenue DESC, ti.book_id ASC";
        }

        else if (sort_by == "profit")
        {
            order_by = "gross_profit DESC, ti.book_id ASC";
        }

        else
        {
            order_by = "copies_sold DESC, ti.book_id ASC";
        }

        // Build the SQL query.
        std::string query =
            "SELECT "
            "ti.book_id, "
            "COALESCE(b.title, 'Unknown book'), "
            "COALESCE(NULLIF(TRIM(b.category), ''), 'Uncategorized') AS category, "
            "COALESCE(SUM(ti.quantity), 0) AS copies_sold, "
            "COALESCE(SUM(ti.quantity * ti.unit_price), 0) AS total_revenue, "
            "COALESCE(SUM("
                "CASE WHEN ti.cost_price IS NOT NULL "
                "THEN ti.quantity * (ti.unit_price - ti.cost_price) "
                "ELSE 0 END"
            "), 0) AS gross_profit, "
            "COALESCE(SUM("
                "CASE WHEN ti.cost_price IS NULL "
                "THEN ti.quantity ELSE 0 END"
            "), 0) AS copies_with_unknown_cost "
            "FROM transaction_items ti "
            "JOIN transactions t "
            "ON t.transaction_id = ti.transaction_id "
            "JOIN books b "
            "ON b.book_id = ti.book_id "
            "WHERE b.is_deleted = FALSE " +
            (category.empty()
                ? std::string("")
                : "AND COALESCE(NULLIF(TRIM(b.category), ''), "
                "'Uncategorized') = '" + escaped_category + "' ") +
            date_filter +
            " GROUP BY ti.book_id, b.title "
            " ORDER BY " + order_by +
            " LIMIT " + std::to_string(limit);

        // Execute the query.
        if (mysql_query(connection, query.c_str()) != 0)
        {
            std::cerr << "Best-selling books SQL error: "
                    << mysql_error(connection) << std::endl;

            return crow::response(
                500,
                "Failed to generate best-selling books report"
            );
        }

        MYSQL_RES* result = mysql_store_result(connection);

        if (result == nullptr)
        {
            return crow::response(
                500,
                "Failed to retrieve best-selling books report"
            );
        }

        crow::json::wvalue report;
        crow::json::wvalue::list books;

        int index = 0;
        MYSQL_ROW row;

        while ((row = mysql_fetch_row(result)) != nullptr)
        {
            crow::json::wvalue book;

            book["book_id"] = row[0] ? std::stoi(row[0]) : 0;
            book["title"] = row[1] ? row[1] : "Unknown book";
            book["category"] = row[2] ? row[2] : "Uncategorized";
            book["copies_sold"] = row[3] ? std::stoi(row[3]) : 0;
            book["total_revenue"] = row[4] ? std::stod(row[4]) : 0.0;
            book["gross_profit"] = row[5] ? std::stod(row[5]) : 0.0;
            book["copies_with_unknown_cost"] = row[6] ? std::stoi(row[6]) : 0;

            books.push_back(std::move(book));
        }

        mysql_free_result(result);

        report["category"] = category;
        report["sort_by"] = sort_by;
        report["books"] = std::move(books);

        return crow::response(report);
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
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
            double cost_price;
            std::string title;
        };

        std::vector<SaleItem> sale_items;

        PreparedStatement book_statement(connection);

        if (!book_statement.isValid())
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to initialize book statement"
            );
        }

        MYSQL_STMT* statement = book_statement.get();

        const char* book_query =
            "SELECT title, price, cost_price, quantity "
            "FROM books "
            "WHERE book_id = ? "
            "AND is_deleted = FALSE";

        if (mysql_stmt_prepare(
            statement,
            book_query,
            strlen(book_query)) != 0)
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to prepare book query"
            );
        }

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

            MYSQL_BIND parameters[1];

            memset(
                parameters,
                0,
                sizeof(parameters)
            );

            parameters[0].buffer_type = MYSQL_TYPE_LONG;

            parameters[0].buffer = &book_id;

            if (mysql_stmt_bind_param(
                    statement,
                    parameters) != 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to bind book parameter"
                );
            }

            if (mysql_stmt_execute(statement) != 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to retrieve book"
                );
            }
        
            char title_buffer[256];
            double price = 0.0;
            double cost_price = 0.0;
            int available_quantity = 0;

            MYSQL_BIND result_bindings[4];

            memset(result_bindings, 0, sizeof(result_bindings));

            unsigned long title_length = 0;

            result_bindings[0].buffer_type = MYSQL_TYPE_STRING;
            result_bindings[0].buffer = title_buffer;
            result_bindings[0].buffer_length = sizeof(title_buffer);
            result_bindings[0].length = &title_length;

            result_bindings[1].buffer_type = MYSQL_TYPE_DOUBLE;
            result_bindings[1].buffer = &price;

            result_bindings[2].buffer_type = MYSQL_TYPE_DOUBLE;
            result_bindings[2].buffer = &cost_price;

            result_bindings[3].buffer_type = MYSQL_TYPE_LONG;
            result_bindings[3].buffer = &available_quantity;

            if (mysql_stmt_bind_result(
                statement,
                result_bindings) != 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to bind book result"
                );
            }

            if (mysql_stmt_store_result(statement) != 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to store book result"
                );
            }

            int fetch_result = mysql_stmt_fetch(statement);

            if (fetch_result == MYSQL_NO_DATA)
            {
                mysql_stmt_free_result(statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    404,
                    "Book not found"
                );
            }

            if (fetch_result != 0)
            {
                mysql_stmt_free_result(statement);
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to fetch book"
                );
            }

            mysql_stmt_free_result(statement);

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
                    title + "\""
                );
            }

            total_amount += price * quantity;

            SaleItem sale_item;

            sale_item.book_id = book_id;
            sale_item.quantity = quantity;
            sale_item.price = price;
            sale_item.cost_price = cost_price;
            sale_item.title = title;

            sale_items.push_back(sale_item);
        }

        /*Create the transaction. */
        PreparedStatement transaction_statement(connection);

        if (!transaction_statement.isValid())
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
            "VALUES(?, ?)";

        if (mysql_stmt_prepare(
            transaction_statement.get(),
            transaction_query,
            strlen(transaction_query)) != 0)
        {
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

        transaction_parameters[0].buffer_type = MYSQL_TYPE_LONG;

        transaction_parameters[0].buffer = &user_id;

        transaction_parameters[1].buffer_type = MYSQL_TYPE_DOUBLE;

        transaction_parameters[1].buffer = &total_amount;

        if (mysql_stmt_bind_param(
            transaction_statement.get(),
            transaction_parameters) != 0)
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to bind transaction parameters"
            );
        }

        if (mysql_stmt_execute(
            transaction_statement.get()) != 0)
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to create transaction"
            );
        }

        unsigned long long transaction_id =
            mysql_stmt_insert_id(
                transaction_statement.get()
            );

        // Transaction Item Statement
        PreparedStatement item_statement(connection);

        if (!item_statement.isValid())
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to initialize transaction item statement"
                );
        }

        const char* item_query =
            "INSERT INTO transaction_items "
            "(transaction_id, book_id, book_title, quantity, "
            "unit_price, cost_price) "
            "VALUES (?, ?, ?, ?, ?, ?)";

        if (mysql_stmt_prepare(
            item_statement.get(),
            item_query,
            strlen(item_query)) != 0)
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to prepare transaction item statement"
            );
        }
        
        // Stock update statement
        PreparedStatement stock_statement(connection);

        if (!stock_statement.isValid())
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
            stock_statement.get(),
            stock_query,
            strlen(stock_query)) != 0)
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to prepare stock statement"
            );
        }

        // Stock check statement
        PreparedStatement stock_check_statement(connection);

        if (!stock_check_statement.isValid())
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to initialize stock check"
            );
        }

        const char* stock_check_query =
            "SELECT quantity, minimum_stock "
            "FROM books "
            "WHERE book_id = ?";

        if (mysql_stmt_prepare(
            stock_check_statement.get(),
            stock_check_query,
            strlen(stock_check_query)) != 0)
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to prepare stock check"
            );
        }

        // Notification statement
        PreparedStatement notification_statement(connection);

        if (!notification_statement.isValid())
        {
            mysql_query(connection, "ROLLBACK");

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
            notification_statement.get(),
            notification_query,
            strlen(notification_query)) != 0)
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to prepare notification statement"
            );
        }

        /*Record each item and reduce its stock.*/
        for (const auto& sale_item : sale_items)
        {
            int book_id = sale_item.book_id;
            int quantity = sale_item.quantity;
            double price = sale_item.price;
            double cost_price = sale_item.cost_price;

            
            MYSQL_BIND item_parameters[6];

            memset(
                item_parameters,
                0,
                sizeof(item_parameters)
            );

            // 1. Transaction ID
            item_parameters[0].buffer_type = MYSQL_TYPE_LONGLONG;
            item_parameters[0].buffer = &transaction_id;
            item_parameters[0].is_unsigned = true;

            // 2. Book ID
            item_parameters[1].buffer_type = MYSQL_TYPE_LONG;
            item_parameters[1].buffer = &book_id;

            // 3. Book title
            item_parameters[2].buffer_type = MYSQL_TYPE_STRING;
            item_parameters[2].buffer = const_cast<char*>(sale_item.title.c_str());
            item_parameters[2].buffer_length = sale_item.title.length();

            // 4. Quantity
            item_parameters[3].buffer_type = MYSQL_TYPE_LONG;
            item_parameters[3].buffer = &quantity;

            // 5. Unit price
            item_parameters[4].buffer_type = MYSQL_TYPE_DOUBLE;
            item_parameters[4].buffer = &price;

            // 6. Cost Price
            item_parameters[5].buffer_type = MYSQL_TYPE_DOUBLE;
            item_parameters[5].buffer = &cost_price;

            if (mysql_stmt_bind_param(
                item_statement.get(),
                item_parameters) != 0)
            {
                mysql_query(connection, "ROLLBACK");
                return crow::response(
                    500,
                    "Failed to bind transaction item"
                );
            }


            if (mysql_stmt_execute(item_statement.get()) != 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to record transaction item"
                );
            }

            /* Reduce stock.*/
            MYSQL_BIND stock_parameters[3];

            memset(
                stock_parameters,
                0,
                sizeof(stock_parameters)
            );

            stock_parameters[0].buffer_type = MYSQL_TYPE_LONG;

            stock_parameters[0].buffer = &quantity;

            stock_parameters[1].buffer_type = MYSQL_TYPE_LONG;

            stock_parameters[1].buffer = &book_id;

            stock_parameters[2].buffer_type = MYSQL_TYPE_LONG;

            stock_parameters[2].buffer = &quantity;

            if (mysql_stmt_bind_param(
                    stock_statement.get(),
                    stock_parameters) != 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to bind stock parameters"
                );
            }

            if (mysql_stmt_execute(stock_statement.get()) != 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to update stock"
                );
            }

            if (mysql_stmt_affected_rows(
                    stock_statement.get()) == 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    400,
                    "Insufficient stock"
                );
            }

            /* Notification */
            MYSQL_BIND notification_parameters[1];
            memset(
                notification_parameters,
                0,
                sizeof(notification_parameters)
            );

            notification_parameters[0].buffer_type =
                MYSQL_TYPE_LONG;

            notification_parameters[0].buffer = &book_id;

            if (mysql_stmt_bind_param(
                    stock_check_statement.get(),
                    notification_parameters) != 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to bind stock check"
                );
            }

            if (mysql_stmt_execute(
                    stock_check_statement.get()) != 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to check updated stock"
                );
            }

            int updated_quantity = 0;
            int minimum_stock = 0;

            MYSQL_BIND notification_result[2];
            memset(
                notification_result,
                0,
                sizeof(notification_result)
            );

            notification_result[0].buffer_type = MYSQL_TYPE_LONG;
            notification_result[0].buffer = &updated_quantity;

            notification_result[1].buffer_type = MYSQL_TYPE_LONG;
            notification_result[1].buffer = &minimum_stock;

            if (mysql_stmt_bind_result(
                stock_check_statement.get(),
                notification_result) != 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to retrieve updated stock"
                );
            }

            if (mysql_stmt_store_result(stock_check_statement.get()) != 0)
            {
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to store stock check result"
                );
            }

            int fetch_result = mysql_stmt_fetch(stock_check_statement.get());

            if (fetch_result != 0 && fetch_result != MYSQL_NO_DATA)
            {
                mysql_stmt_free_result(stock_check_statement.get());
                mysql_query(connection, "ROLLBACK");

                return crow::response(
                    500,
                    "Failed to fetch updated stock"
                );
            }

            if (fetch_result == 0)
            {
                std::string message;

                if (updated_quantity == 0)
                {
                    message = sale_item.title + " is out of stock.";
                }
                else if (
                    updated_quantity < minimum_stock &&
                    updated_quantity + quantity >= minimum_stock)
                {
                    message = sale_item.title + " is low on stock. "
                        "Remaining quantity: " +
                        std::to_string(updated_quantity) + ".";
                }

                if (!message.empty())
                {
                    MYSQL_BIND notification_bind[2];

                    memset(
                        notification_bind,
                        0,
                        sizeof(notification_bind)
                    );

                    unsigned long message_length =
                        static_cast<unsigned long>(message.length());

                    notification_bind[0].buffer_type = MYSQL_TYPE_LONG;
                    notification_bind[0].buffer = &book_id;

                    notification_bind[1].buffer_type = MYSQL_TYPE_STRING;
                    notification_bind[1].buffer = message.data();
                    notification_bind[1].buffer_length = message_length;

                    if (mysql_stmt_bind_param(
                        notification_statement.get(),
                        notification_bind) != 0)
                    {
                        mysql_stmt_free_result(
                            stock_check_statement.get()
                        );

                        mysql_query(connection, "ROLLBACK");

                        return crow::response(
                            500,
                            "Failed to bind notification parameters"
                        );
                    }

                    if (mysql_stmt_execute(
                        notification_statement.get()) != 0)
                    {
                        mysql_stmt_free_result(
                            stock_check_statement.get()
                        );

                        mysql_query(connection, "ROLLBACK");

                        return crow::response(
                            500,
                            "Failed to create notification"
                        );
                    }
                }
            }

            mysql_stmt_free_result(
                stock_check_statement.get()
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
        }

        std::string sale_description =
            "Completed sale with " +
            std::to_string(sale_items.size()) +
            " different book title(s).";

        if (!logSaleActivity(
            connection,
            user_id,
            transaction_id,
            sale_description))
        {
            mysql_query(connection, "ROLLBACK");

            return crow::response(
                500,
                "Failed to record sale activity"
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
    CROW_ROUTE(app, "/notifications")([](const crow::request& req)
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin" &&
            role != "cashier" &&
            role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }

        std::string query =
            "SELECT n.notification_id, n.book_id, n.report_id, n.message, "
            "COALESCE(uns.is_read, 0) AS is_read, n.created_at "
            "FROM notifications AS n "
            "LEFT JOIN user_notification_status AS uns "
            "ON n.notification_id = uns.notification_id "
            "AND uns.user_id = " + std::to_string(user_id) + " ";

        if (role == "cashier")
        {
            query += "WHERE n.report_id IS NOT NULL ";
        }
        else
        {
            query += "WHERE n.report_id IS NULL ";
        }

        query += "ORDER BY n.created_at DESC";

        if (mysql_query(connection, query.c_str()) != 0)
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

            // Book notifications have a book_id; report notifications may not.
            if (row[1] != nullptr)
            {
                notifications[index]["book_id"] = std::stoi(row[1]);
            }

            // Daily report notifications have a report_id.
            if (row[2] != nullptr)
            {
                notifications[index]["report_id"] = std::stoi(row[2]);
            }

            notifications[index]["message"] = row[3] ? row[3] : "";
            notifications[index]["is_read"] = std::stoi(row[4]);
            notifications[index]["created_at"] = row[5] ? row[5] : "";

            index++;
        }

        mysql_free_result(result);

        return crow::response(notifications);
    });

    // Endpoint to mark notification as read
    CROW_ROUTE(app, "/notifications/<int>/read").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req, int notification_id)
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin" &&
            role != "cashier" &&
            role != "storekeeper")
        {
            return crow::response(403, "Access denied");
        }

        std::string query =
            "INSERT INTO user_notification_status "
            "(notification_id, user_id, is_read, read_at) "
            "VALUES (" + std::to_string(notification_id) + ", " +
            std::to_string(user_id) + ", 1, NOW()) "
            "ON DUPLICATE KEY UPDATE is_read = 1, read_at = NOW()";

        if (mysql_query(connection, query.c_str()) != 0)
        {
            return crow::response(500, "Failed to mark notification as read");
        }

        crow::json::wvalue response;
        response["message"] = "Notification marked as read";

        return crow::response(response);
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
            "SELECT user_id, full_name, password_hash, role, "
            "must_change_password "
            "FROM users WHERE username = ? AND is_active = TRUE";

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

        MYSQL_BIND output_bind[5]{};

        int user_id;
        char full_name[101];
        char password_hash[256];
        char role[20];
        signed char must_change_password;

        unsigned long full_name_length;
        unsigned long password_hash_length;
        unsigned long role_length;
        my_bool must_change_password_is_null = 0;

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

        output_bind[4].buffer_type = MYSQL_TYPE_TINY;
        output_bind[4].buffer = &must_change_password;
        output_bind[4].is_unsigned = 0;
        output_bind[4].is_null = &must_change_password_is_null;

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

        // Validate returned string lengths before accessing the buffers.
        if (full_name_length >= sizeof(full_name) ||
            password_hash_length >= sizeof(password_hash) ||
            role_length >= sizeof(role))
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Invalid user data received");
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

        const char* session_query =
            "INSERT INTO sessions (user_id, token, expires_at) "
            "VALUES (?, ?, DATE_ADD(NOW(), INTERVAL 1 DAY))";

        MYSQL_STMT* session_stmt = mysql_stmt_init(connection);

        if (session_stmt == nullptr)
        {
            return crow::response(500, "Failed to initialize session statement");
        }

        if (mysql_stmt_prepare(
            session_stmt,
            session_query,
            static_cast<unsigned long>(strlen(session_query))) != 0)
        {
            mysql_stmt_close(session_stmt);
            return crow::response(500, "Failed to prepare session query");
        }

        MYSQL_BIND session_bind[2]{};

        session_bind[0].buffer_type = MYSQL_TYPE_LONG;
        session_bind[0].buffer = &user_id;

        session_bind[1].buffer_type = MYSQL_TYPE_STRING;
        session_bind[1].buffer = session_token.data();
        session_bind[1].buffer_length =
            static_cast<unsigned long>(session_token.length());

        if (mysql_stmt_bind_param(session_stmt, session_bind) != 0)
        {
            mysql_stmt_close(session_stmt);
            return crow::response(500, "Failed to bind session parameters");
        }

        if (mysql_stmt_execute(session_stmt) != 0)
        {
            mysql_stmt_close(session_stmt);
            return crow::response(500, "Failed to create session");
        }

        mysql_stmt_close(session_stmt);

        // Log successful login.
        logActivity(
            connection,
            user_id,
            0,
            "",
            "user_login",
            std::string(full_name) +
            " (Username: " + username + ") logged into the system."
        );


        crow::json::wvalue response;

        response["message"] = "Login successful";
        response["user_id"] = user_id;
        response["full_name"] = std::string(full_name);
        response["username"] = username;
        response["role"] = std::string(role);
        response["token"] = session_token;
        response["must_change_password"] = (must_change_password != 0);

        return crow::response(200, response);
    });

    // Logout Endpoint
    CROW_ROUTE(app, "/logout").methods(crow::HTTPMethod::POST)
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

        int user_id = 0;
        std::string role;

        if (!authenticateSession(connection, token, user_id, role))
        {
            return crow::response(401, "Invalid or expired session");
        }

        // Retrieve the user's details before deleting the session
        const char* query =
            "SELECT full_name, username FROM users WHERE user_id = ?";

        MYSQL_STMT* statement = mysql_stmt_init(connection);

        if (statement == nullptr)
        {
            return crow::response(500, "Failed to initialize statement");
        }

        if (mysql_stmt_prepare(
                statement, query,
                static_cast<unsigned long>(strlen(query))) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to prepare query");
        }

        MYSQL_BIND input_bind[1]{};

        input_bind[0].buffer_type = MYSQL_TYPE_LONG;
        input_bind[0].buffer = &user_id;

        if (mysql_stmt_bind_param(statement, input_bind) != 0 ||
            mysql_stmt_execute(statement) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to retrieve user details");
        }

        MYSQL_BIND output_bind[2]{};

        char full_name[101]{};
        char username[51]{};

        unsigned long full_name_length = 0;
        unsigned long username_length = 0;

        output_bind[0].buffer_type = MYSQL_TYPE_STRING;
        output_bind[0].buffer = full_name;
        output_bind[0].buffer_length = sizeof(full_name) - 1;
        output_bind[0].length = &full_name_length;

        output_bind[1].buffer_type = MYSQL_TYPE_STRING;
        output_bind[1].buffer = username;
        output_bind[1].buffer_length = sizeof(username) - 1;
        output_bind[1].length = &username_length;

        if (mysql_stmt_bind_result(statement, output_bind) != 0 ||
            mysql_stmt_fetch(statement) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to retrieve user details");
        }

        if (full_name_length >= sizeof(full_name) ||
            username_length >= sizeof(username))
        {
            mysql_stmt_close(statement);
            return crow::response(500, "User details are too long");
        }

        full_name[full_name_length] = '\0';
        username[username_length] = '\0';

        mysql_stmt_close(statement);

        // Invalidate the session
        if (!invalidateSession(connection, token))
        {
            return crow::response(500, "Failed to end session");
        }

        // Record the logout activity
        logActivity(
            connection,
            user_id,
            0,
            "",
            "user_logout",
            std::string(full_name) +
            " (Username: " + std::string(username) + ") logged out of the system."
        );

        return crow::response(200, "Logged out successfully");
    });

    // Change password
    CROW_ROUTE(app, "/change-password").methods(crow::HTTPMethod::POST)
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

        if (!mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change is not required");
        }

        // Retrieve the user's full name and username.
        const char* user_query =
            "SELECT full_name, username FROM users WHERE user_id = ?";

        MYSQL_STMT* user_stmt = mysql_stmt_init(connection);

        if (user_stmt == nullptr)
        {
            return crow::response(500, "Failed to initialize user lookup");
        }

        if (mysql_stmt_prepare(
            user_stmt,
            user_query,
            static_cast<unsigned long>(strlen(user_query))) != 0)
        {
            mysql_stmt_close(user_stmt);
            return crow::response(500, "Failed to prepare user lookup");
        }

        MYSQL_BIND user_input[1]{};

        user_input[0].buffer_type = MYSQL_TYPE_LONG;
        user_input[0].buffer = &user_id;

        if (mysql_stmt_bind_param(user_stmt, user_input) != 0 ||
            mysql_stmt_execute(user_stmt) != 0)
        {
            mysql_stmt_close(user_stmt);
            return crow::response(500, "Failed to retrieve user details");
        }

        char full_name_buffer[101]{};
        char username_buffer[51]{};

        unsigned long full_name_length = 0;
        unsigned long username_length = 0;

        MYSQL_BIND user_output[2]{};

        user_output[0].buffer_type = MYSQL_TYPE_STRING;
        user_output[0].buffer = full_name_buffer;
        user_output[0].buffer_length = sizeof(full_name_buffer) - 1;
        user_output[0].length = &full_name_length;

        user_output[1].buffer_type = MYSQL_TYPE_STRING;
        user_output[1].buffer = username_buffer;
        user_output[1].buffer_length = sizeof(username_buffer) - 1;
        user_output[1].length = &username_length;

        if (mysql_stmt_bind_result(user_stmt, user_output) != 0)
        {
            mysql_stmt_close(user_stmt);
            return crow::response(500, "Failed to read user details");
        }

        int user_fetch_result = mysql_stmt_fetch(user_stmt);

        mysql_stmt_close(user_stmt);

        if (user_fetch_result != 0)
        {
            if (user_fetch_result == MYSQL_NO_DATA)
            {
                return crow::response(404, "User account not found");
            }

            return crow::response(500, "Failed to retrieve user details");
        }

        full_name_buffer[full_name_length] = '\0';
        username_buffer[username_length] = '\0';

        std::string full_name = full_name_buffer;
        std::string username = username_buffer;

        auto body = crow::json::load(req.body);

        if (!body)
        {
            return crow::response(400, "Invalid JSON");
        }

        if (!body.has("current_password") ||
            !body.has("new_password") ||
            !body.has("confirm_password"))
        {
            return crow::response(400, "All password fields are required");
        }

        if (body["current_password"].t() != crow::json::type::String ||
            body["new_password"].t() != crow::json::type::String ||
            body["confirm_password"].t() != crow::json::type::String)
        {
            return crow::response(400, "Password fields must be strings");
        }

        std::string current_password = body["current_password"].s();
        std::string new_password = body["new_password"].s();
        std::string confirm_password = body["confirm_password"].s();

        if (current_password.empty() ||
            new_password.empty() ||
            confirm_password.empty())
        {
            return crow::response(400, "All password fields are required");
        }

        if (new_password != confirm_password)
        {
            return crow::response(400, "New passwords do not match");
        }

        if (new_password.length() < 8)
        {
            return crow::response(400, "Password must be at least 8 characters");
        }

        if (current_password == new_password)
        {
            return crow::response(400, "New password must differ from current password");
        }

        // Retrieve the current password hash for this user.
        MYSQL_STMT* statement = mysql_stmt_init(connection);

        if (statement == nullptr)
        {
            return crow::response(500, "Failed to initialize database statement");
        }

        const char* select_query =
            "SELECT password_hash FROM users WHERE user_id = ?";

        if (mysql_stmt_prepare(statement, select_query, strlen(select_query)) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to prepare password query");
        }

        MYSQL_BIND input_bind[1]{};
        input_bind[0].buffer_type = MYSQL_TYPE_LONG;
        input_bind[0].buffer = &user_id;

        if (mysql_stmt_bind_param(statement, input_bind) != 0 ||
            mysql_stmt_execute(statement) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to retrieve password");
        }

        char stored_hash[256]{};
        unsigned long hash_length = 0;

        MYSQL_BIND output_bind[1]{};
        output_bind[0].buffer_type = MYSQL_TYPE_STRING;
        output_bind[0].buffer = stored_hash;
        output_bind[0].buffer_length = sizeof(stored_hash) - 1;
        output_bind[0].length = &hash_length;

        if (mysql_stmt_bind_result(statement, output_bind) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to bind password result");
        }

        int fetch_result = mysql_stmt_fetch(statement);

        if (fetch_result == MYSQL_NO_DATA)
        {
            mysql_stmt_close(statement);
            return crow::response(404, "User account not found");
        }

        if (fetch_result != 0 && fetch_result != MYSQL_DATA_TRUNCATED)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to read password");
        }

        if (hash_length >= sizeof(stored_hash))
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Stored password hash is too long");
        }

        stored_hash[hash_length] = '\0';
        mysql_stmt_close(statement);

        if (!verifyPassword(current_password, std::string(stored_hash)))
        {
            return crow::response(401, "Current password is incorrect");
        }

        std::string new_password_hash = hashPassword(new_password);

        if (new_password_hash.empty())
        {
            return crow::response(500, "Failed to hash new password");
        }

        // Begin transaction.
        if (mysql_query(connection, "START TRANSACTION") != 0)
        {
            return crow::response(500, "Failed to start transaction");
        }

        // Update password and clear forced-change flag.
        MYSQL_STMT* update_statement = mysql_stmt_init(connection);

        if (update_statement == nullptr)
        {
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to initialize update statement");
        }

        const char* update_query =
            "UPDATE users SET password_hash = ?, must_change_password = FALSE "
            "WHERE user_id = ?";

        if (mysql_stmt_prepare(
                update_statement, update_query,
                static_cast<unsigned long>(strlen(update_query))) != 0)
        {
            mysql_stmt_close(update_statement);
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to prepare password update");
        }

        unsigned long new_hash_length =
            static_cast<unsigned long>(new_password_hash.length());

        MYSQL_BIND update_bind[2]{};

        update_bind[0].buffer_type = MYSQL_TYPE_STRING;
        update_bind[0].buffer = new_password_hash.data();
        update_bind[0].buffer_length = new_hash_length;
        update_bind[0].length = &new_hash_length;

        update_bind[1].buffer_type = MYSQL_TYPE_LONG;
        update_bind[1].buffer = &user_id;

        if (mysql_stmt_bind_param(update_statement, update_bind) != 0 ||
            mysql_stmt_execute(update_statement) != 0)
        {
            mysql_stmt_close(update_statement);
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to update password");
        }

        mysql_stmt_close(update_statement);

        // Invalidate the session used for this password change.
        if (!invalidateSession(connection, token))
        {
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to invalidate session");
        }

        // Commit both operations.
        if (mysql_query(connection, "COMMIT") != 0)
        {
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to complete password change");
        }

        // Log password change activity.
        logActivity(
            connection,
            user_id,
            0,
            "",
            "password_change",
            full_name +
            " (Username: " + username + ") changed password."
        );

        return crow::response(200, "Password changed successfully");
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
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

        if (!body.has("full_name") ||
            !body.has("username") ||
            !body.has("role") ||
            !body.has("phone_number") ||
            body["full_name"].t() != crow::json::type::String ||
            body["username"].t() != crow::json::type::String ||
            body["role"].t() != crow::json::type::String ||
            body["phone_number"].t() != crow::json::type::String)
        {
            return crow::response(400, "All fields are required as strings");
        }

        std::string full_name = body["full_name"].s();
        std::string username = body["username"].s();
        std::string new_role = body["role"].s();
        std::string phone_number = body["phone_number"].s();

        if (full_name.empty() ||
            username.empty() ||
            new_role.empty() ||
            phone_number.empty())
        {
            return crow::response(400, "All fields are required");
        }

        if (username.find_first_of(" \t\n\r\f\v") != std::string::npos)
        {
            return crow::response(400, "Username cannot contain spaces.");
        }

        if (new_role != "admin" &&
            new_role != "cashier" &&
            new_role != "storekeeper")
        {
            return crow::response(400, "Invalid role");
        }

        // Generate the initial password.
        std::string password = username + "123!";

        // Store only the password hash.
        std::string password_hash = hashPassword(password);

        if (password_hash.empty())
        {
            return crow::response(500, "Failed to hash password");
        }

        const char* query =
            "INSERT INTO users "
            "(full_name, username, password_hash, role, phone_number, "
            "must_change_password) "
            "VALUES (?, ?, ?, ?, ?, TRUE)";

        MYSQL_STMT* stmt = mysql_stmt_init(connection);

        if (stmt == nullptr)
        {
            return crow::response(500, "Failed to initialize database statement");
        }

        if (mysql_stmt_prepare(stmt, query, strlen(query)) != 0)
        {
            mysql_stmt_close(stmt);
            return crow::response(
                500,
                "Failed to prepare user creation"
            );
        }

        std::string values[] = {
            full_name,
            username,
            password_hash,
            new_role,
            phone_number
        };

        MYSQL_BIND bind[5] = {};
        unsigned long lengths[5];

        for (int i = 0; i < 5; i++)
        {
            lengths[i] = static_cast<unsigned long>(values[i].length());

            bind[i].buffer_type = MYSQL_TYPE_STRING;
            bind[i].buffer = values[i].data();
            bind[i].buffer_length = lengths[i];
            bind[i].length = &lengths[i];
        }

        if (mysql_stmt_bind_param(stmt, bind) != 0)
        {
            mysql_stmt_close(stmt);
            return crow::response(
                500, 
                "Failed to bind user data"
            );
        }

        if (mysql_stmt_execute(stmt) != 0)
        {
            unsigned int error_code = mysql_stmt_errno(stmt);

            mysql_stmt_close(stmt);

            if (error_code == 1062)
            {
                return crow::response(
                    409,
                    "Username already exists"
                );
            }

            return crow::response(500, "Failed to create user");
        }

        mysql_stmt_close(stmt);

        // Log activity
        logActivity(
            connection,
            user_id,
            0,
            "",
            "user_creation",
            full_name +
            " (Username: " + username +
            ", Role: " + new_role + ")."
        );

        crow::json::wvalue response;
        response["message"] = "User created successfully.";
        response["initial_password"] = password;

        return crow::response(201, response);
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

        if (mysql_query(connection,
            "SELECT user_id, full_name, username, role, "
            "phone_number, created_at, is_active FROM users" ))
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
            users[index]["full_name"] = row[1] ? row[1] : "";
            users[index]["username"] = row[2] ? row[2] : "";
            users[index]["role"] = row[3] ? row[3] : "";
            users[index]["phone_number"] = row[4] ? row[4] : "";
            users[index]["created_at"] = row[5] ? row[5] : "";
            users[index]["is_active"] = (std::stoi(row[6]) != 0);

            index++;
        }

        mysql_free_result(result);

        return crow::response(users);
    });

    // Lets the admin update the user's name, username, role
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

            if (mustChangePassword(connection, user_id))
            {
                return crow::response(403, "Password change required");
            }

            if (role != "admin")
            {
                return crow::response(403, "Access denied");
            }

            if (target_user_id <= 0)
            {
                return crow::response(400, "Invalid user ID");
            }

            auto body = crow::json::load(req.body);

            if (!body)
            {
                return crow::response(400, "Invalid JSON");
            }

            if (!body.has("full_name") ||
                !body.has("username") ||
                !body.has("role") ||
                !body.has("phone_number") ||
                body["full_name"].t() != crow::json::type::String ||
                body["username"].t() != crow::json::type::String ||
                body["role"].t() != crow::json::type::String ||
                body["phone_number"].t() != crow::json::type::String)
            {
                return crow::response(
                    400, "Full name, username, role and phone number are required");
            }

            std::string full_name = body["full_name"].s();
            std::string username = body["username"].s();
            std::string new_role = body["role"].s();
            std::string phone_number = body["phone_number"].s();

            if (full_name.empty() || username.empty() ||
                new_role.empty() || phone_number.empty())
            {
                return crow::response(400, "User fields cannot be empty");
            }

            if (username.find_first_of(" \t\n\r\f\v") != std::string::npos)
            {
                return crow::response(400, "Username cannot contain spaces.");
            }

            if (new_role != "admin" &&
                new_role != "cashier" &&
                new_role != "storekeeper")
            {
                return crow::response(400, "Invalid role");
            }

            // Retrieve the user's existing details.
            std::string select_query =
                "SELECT full_name, username, role, phone_number "
                "FROM users WHERE user_id = " +
                std::to_string(target_user_id);

            if (mysql_query(connection, select_query.c_str()) != 0)
            {
                std::cerr << "Failed to retrieve existing user details: "
                        << mysql_error(connection)
                        << std::endl;

                return crow::response(500, "Failed to retrieve existing user details");
            }

            MYSQL_RES* result = mysql_store_result(connection);

            if (result == nullptr)
            {
                std::cerr << "Failed to store user lookup result: "
                        << mysql_error(connection)
                        << std::endl;

                return crow::response(500, "Failed to retrieve existing user details");
            }

            MYSQL_ROW row = mysql_fetch_row(result);

            if (row == nullptr)
            {
                mysql_free_result(result);
                return crow::response(404, "User not found");
            }

            unsigned long* lengths = mysql_fetch_lengths(result);

            if (lengths == nullptr)
            {
                mysql_free_result(result);
                return crow::response(500, "Failed to read existing user details");
            }

            std::string previous_full_name(row[0], lengths[0]);
            std::string previous_username(row[1], lengths[1]);
            std::string previous_role(row[2], lengths[2]);
            std::string previous_phone_number(row[3], lengths[3]);

            mysql_free_result(result);

            // Build the audit description.
            bool fields_changed = false;

            std::string activity_description = previous_full_name;

            if (previous_full_name != full_name)
            {
                activity_description +=
                    "\nFull name: " + previous_full_name +
                    " → " + full_name;

                fields_changed = true;
            }

            if (previous_username != username)
            {
                activity_description +=
                    "\nUsername: " + previous_username +
                    " → " + username;

                fields_changed = true;
            }

            if (previous_role != new_role)
            {
                activity_description +=
                    "\nRole: " + previous_role +
                    " → " + new_role;

                fields_changed = true;
            }

            if (previous_phone_number != phone_number)
            {
                activity_description +=
                    "\nPhone number: " + previous_phone_number +
                    " → " + phone_number;

                fields_changed = true;
            }

            // Update the user.
            const char* query =
                "UPDATE users SET full_name = ?, username = ?, "
                "role = ?, phone_number = ? WHERE user_id = ?";

            MYSQL_STMT* statement = mysql_stmt_init(connection);

            if (statement == nullptr)
            {
                return crow::response(500, "Failed to initialize database statement");
            }

            if (mysql_stmt_prepare(
                statement,
                query,
                static_cast<unsigned long>(strlen(query))) != 0)
            {
                std::cerr << "Failed to prepare user update: "
                        << mysql_stmt_error(statement)
                        << std::endl;

                mysql_stmt_close(statement);

                return crow::response(500, "Failed to prepare user update");
            }

            unsigned long full_name_length =
                static_cast<unsigned long>(full_name.length());

            unsigned long username_length =
                static_cast<unsigned long>(username.length());

            unsigned long role_length =
                static_cast<unsigned long>(new_role.length());

            unsigned long phone_length =
                static_cast<unsigned long>(phone_number.length());

            MYSQL_BIND params[5]{};

            params[0].buffer_type = MYSQL_TYPE_STRING;
            params[0].buffer = full_name.data();
            params[0].buffer_length = full_name_length;
            params[0].length = &full_name_length;

            params[1].buffer_type = MYSQL_TYPE_STRING;
            params[1].buffer = username.data();
            params[1].buffer_length = username_length;
            params[1].length = &username_length;

            params[2].buffer_type = MYSQL_TYPE_STRING;
            params[2].buffer = new_role.data();
            params[2].buffer_length = role_length;
            params[2].length = &role_length;

            params[3].buffer_type = MYSQL_TYPE_STRING;
            params[3].buffer = phone_number.data();
            params[3].buffer_length = phone_length;
            params[3].length = &phone_length;

            params[4].buffer_type = MYSQL_TYPE_LONG;
            params[4].buffer = &target_user_id;

            if (mysql_stmt_bind_param(statement, params) != 0)
            {
                std::cerr << "Failed to bind user update parameters: "
                        << mysql_stmt_error(statement)
                        << std::endl;

                mysql_stmt_close(statement);

                return crow::response(500, "Failed to bind user update parameters");
            }

            if (mysql_stmt_execute(statement) != 0)
            {
                unsigned int error_code = mysql_stmt_errno(statement);

                std::cerr << "Failed to update user: "
                          << mysql_stmt_error(statement)
                          << std::endl;

                mysql_stmt_close(statement);

                if (error_code == 1062)
                {
                    return crow::response(409, "Username already exists");
                }

                return crow::response(500, "Failed to update user");
            }

            mysql_stmt_close(statement);

            // Record the activity only when something actually changed.
            if (fields_changed)
            {
                logActivity(
                    connection,
                    user_id,
                    0,
                    "",
                    "user_update",
                    activity_description
                );
            }

            return crow::response(200, "User updated successfully");
        });


    // Password reset for users by admin
    CROW_ROUTE(app, "/users/<int>/reset-password").methods(crow::HTTPMethod::POST)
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

        int admin_user_id = 0;
        std::string role;

        if (!authenticateSession(connection, token, admin_user_id, role))
        {
            return crow::response(401, "Unauthorized");
        }

        if (role != "admin")
        {
            return crow::response(403, "Admin access required");
        }

        if (mustChangePassword(connection, admin_user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (target_user_id <= 0)
        {
            return crow::response(400, "Invalid user ID");
        }

        // Get the target user's full name and username.
        const char* select_query =
            "SELECT full_name, username FROM users WHERE user_id = ?";

        MYSQL_STMT* select_stmt = mysql_stmt_init(connection);

        if (select_stmt == nullptr)
        {
            return crow::response(500, "Database statement initialization failed");
        }

        if (mysql_stmt_prepare(
            select_stmt, select_query,
            static_cast<unsigned long>(strlen(select_query))) != 0)
        {
            mysql_stmt_close(select_stmt);
            return crow::response(500, "Database query preparation failed");
        }

        MYSQL_BIND select_input[1]{};

        select_input[0].buffer_type = MYSQL_TYPE_LONG;
        select_input[0].buffer = &target_user_id;

        if (mysql_stmt_bind_param(select_stmt, select_input) != 0 ||
            mysql_stmt_execute(select_stmt) != 0)
        {
            mysql_stmt_close(select_stmt);
            return crow::response(500, "Failed to retrieve user");
        }

        char full_name_buffer[101]{};
        char username_buffer[51]{};

        unsigned long full_name_length = 0;
        unsigned long username_length = 0;

        MYSQL_BIND select_output[2]{};

        select_output[0].buffer_type = MYSQL_TYPE_STRING;
        select_output[0].buffer = full_name_buffer;
        select_output[0].buffer_length = sizeof(full_name_buffer) - 1;
        select_output[0].length = &full_name_length;

        select_output[1].buffer_type = MYSQL_TYPE_STRING;
        select_output[1].buffer = username_buffer;
        select_output[1].buffer_length = sizeof(username_buffer) - 1;
        select_output[1].length = &username_length;

        if (mysql_stmt_bind_result(select_stmt, select_output) != 0)
        {
            mysql_stmt_close(select_stmt);
            return crow::response(500, "Failed to read user details");
        }

        int fetch_result = mysql_stmt_fetch(select_stmt);

        mysql_stmt_close(select_stmt);

        if (fetch_result != 0)
        {
            return crow::response(404, "User not found");
        }

        full_name_buffer[full_name_length] = '\0';
        username_buffer[username_length] = '\0';

        std::string full_name = full_name_buffer;
        std::string username = username_buffer;

        // Generate and hash the initial password.
        std::string initial_password = username + "123!";
        std::string password_hash = hashPassword(initial_password);

        if (password_hash.empty())
        {
            return crow::response(500, "Failed to hash initial password");
        }

        // Start transaction.
        if (mysql_query(connection, "START TRANSACTION") != 0)
        {
            return crow::response(500, "Failed to start password reset transaction");
        }

        // Update password and require a change on next login.
        const char* update_query =
            "UPDATE users SET password_hash = ?, "
            "must_change_password = TRUE WHERE user_id = ?";

        MYSQL_STMT* update_stmt = mysql_stmt_init(connection);

        if (update_stmt == nullptr)
        {
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to initialize password update");
        }

        if (mysql_stmt_prepare(
            update_stmt,
            update_query,
            static_cast<unsigned long>(strlen(update_query))) != 0)
        {
            mysql_stmt_close(update_stmt);
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to prepare password update");
        }

        unsigned long hash_length =
            static_cast<unsigned long>(password_hash.length());

        MYSQL_BIND update_input[2]{};

        update_input[0].buffer_type = MYSQL_TYPE_STRING;
        update_input[0].buffer = password_hash.data();
        update_input[0].buffer_length = hash_length;
        update_input[0].length = &hash_length;

        update_input[1].buffer_type = MYSQL_TYPE_LONG;
        update_input[1].buffer = &target_user_id;

        if (mysql_stmt_bind_param(update_stmt, update_input) != 0 ||
            mysql_stmt_execute(update_stmt) != 0)
        {
            std::cerr << "Password update error: "
                    << mysql_stmt_error(update_stmt)
                    << std::endl;

            mysql_stmt_close(update_stmt);
            mysql_query(connection, "ROLLBACK");

            return crow::response(500, "Failed to reset password");
        }

        mysql_stmt_close(update_stmt);


        // Revoke all existing sessions belonging to the target user.
        const char* delete_query =
            "DELETE FROM sessions WHERE user_id = ?";

        MYSQL_STMT* delete_stmt = mysql_stmt_init(connection);

        if (delete_stmt == nullptr)
        {
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to initialize session revocation");
        }

        if (mysql_stmt_prepare(
            delete_stmt,
            delete_query,
            static_cast<unsigned long>(strlen(delete_query))) != 0)
        {
            mysql_stmt_close(delete_stmt);
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to prepare session revocation");
        }

        MYSQL_BIND delete_input[1]{};

        delete_input[0].buffer_type = MYSQL_TYPE_LONG;
        delete_input[0].buffer = &target_user_id;

        if (mysql_stmt_bind_param(delete_stmt, delete_input) != 0 ||
            mysql_stmt_execute(delete_stmt) != 0)
        {
            std::cerr << "Session revocation error: "
                    << mysql_stmt_error(delete_stmt)
                    << std::endl;

            mysql_stmt_close(delete_stmt);
            mysql_query(connection, "ROLLBACK");

            return crow::response(500, "Failed to revoke user sessions");
        }

        mysql_stmt_close(delete_stmt);


        // Commit both operations.
        if (mysql_query(connection, "COMMIT") != 0)
        {
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to complete password reset");
        }

        // Log activity.
        logActivity(
            connection,
            admin_user_id,
            0,
            "",
            "password_reset",
            "User: " + full_name +
            " (Username: " + username + ")."
        );

        // Return the temporary password only after successful commit.
        crow::json::wvalue response;

        response["message"] = "Password reset successfully";
        response["initial_password"] = initial_password;
        response["must_change_password"] = true;
        response["sessions_revoked"] = true;
        response["action_required"] = "login_again";

        return crow::response(200, response);
    });


    // Deactivate users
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

        if (target_user_id <= 0)
        {
            return crow::response(400, "Invalid user ID");
        }

        if (target_user_id == user_id)
        {
            return crow::response(400, "You cannot delete your own account");
        }

        if (mysql_query(connection, "START TRANSACTION") != 0)
        {
            return crow::response(500, "Failed to start deletion transaction");
        }

        // Retrieve the target user's full name and role, and lock their row.
        const char* select_query =
            "SELECT full_name, username, role FROM users WHERE user_id = ? FOR UPDATE";

        MYSQL_STMT* select_stmt = mysql_stmt_init(connection);

        if (select_stmt == nullptr)
        {
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Database statement initialization failed");
        }

        if (mysql_stmt_prepare(
            select_stmt, select_query,
            static_cast<unsigned long>(strlen(select_query))) != 0)
        {
            mysql_stmt_close(select_stmt);
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to prepare user lookup");
        }

        MYSQL_BIND select_input[1]{};

        select_input[0].buffer_type = MYSQL_TYPE_LONG;
        select_input[0].buffer = &target_user_id;

        if (mysql_stmt_bind_param(select_stmt, select_input) != 0 ||
            mysql_stmt_execute(select_stmt) != 0)
        {
            mysql_stmt_close(select_stmt);
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to retrieve user");
        }

        char full_name_buffer[101]{};
        char target_role_buffer[32]{};

        unsigned long full_name_length = 0;
        unsigned long target_role_length = 0;

        char username_buffer[51]{};
        unsigned long username_length = 0;

        MYSQL_BIND select_output[3]{};

        select_output[0].buffer_type = MYSQL_TYPE_STRING;
        select_output[0].buffer = full_name_buffer;
        select_output[0].buffer_length = sizeof(full_name_buffer) - 1;
        select_output[0].length = &full_name_length;

        select_output[1].buffer_type = MYSQL_TYPE_STRING;
        select_output[1].buffer = username_buffer;
        select_output[1].buffer_length = sizeof(username_buffer) - 1;
        select_output[1].length = &username_length;

        select_output[2].buffer_type = MYSQL_TYPE_STRING;
        select_output[2].buffer = target_role_buffer;
        select_output[2].buffer_length = sizeof(target_role_buffer) - 1;
        select_output[2].length = &target_role_length;

        if (mysql_stmt_bind_result(select_stmt, select_output) != 0)
        {
            mysql_stmt_close(select_stmt);
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to read user details");
        }

        int fetch_result = mysql_stmt_fetch(select_stmt);

        mysql_stmt_close(select_stmt);

        if (fetch_result != 0)
        {
            mysql_query(connection, "ROLLBACK");

            if (fetch_result == MYSQL_NO_DATA)
            {
                return crow::response(404, "User not found");
            }

            return crow::response(500, "Failed to retrieve user details");
        }

        full_name_buffer[full_name_length] = '\0';
        username_buffer[username_length] = '\0';
        target_role_buffer[target_role_length] = '\0';

        std::string full_name = full_name_buffer;
        std::string username = username_buffer;
        std::string target_role = target_role_buffer;

        // Prevent deletion of the last administrator.
        if (target_role == "admin")
        {
            if (mysql_query(
                    connection,
                    "SELECT COUNT(*) FROM users "
                    "WHERE role = 'admin' AND is_active = TRUE") != 0)
            {
                mysql_query(connection, "ROLLBACK");
                return crow::response(500, "Failed to check administrator count");
            }

            MYSQL_RES* count_result = mysql_store_result(connection);

            if (count_result == nullptr)
            {
                mysql_query(connection, "ROLLBACK");
                return crow::response(500, "Failed to retrieve administrator count");
            }

            MYSQL_ROW count_row = mysql_fetch_row(count_result);
            int admin_count = count_row ? std::stoi(count_row[0]) : 0;

            mysql_free_result(count_result);

            if (admin_count <= 1)
            {
                mysql_query(connection, "ROLLBACK");
                return crow::response(
                    409, "Cannot delete the last administrator");
            }
        }

        // Revoke all sessions belonging to the target user.
        const char* delete_sessions_query =
            "DELETE FROM sessions WHERE user_id = ?";

        MYSQL_STMT* sessions_stmt = mysql_stmt_init(connection);

        if (sessions_stmt == nullptr)
        {
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to initialize session deletion");
        }

        if (mysql_stmt_prepare(
            sessions_stmt,
            delete_sessions_query,
            static_cast<unsigned long>(strlen(delete_sessions_query))) != 0)
        {
            mysql_stmt_close(sessions_stmt);
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to prepare session deletion");
        }

        MYSQL_BIND sessions_input[1]{};
        sessions_input[0].buffer_type = MYSQL_TYPE_LONG;
        sessions_input[0].buffer = &target_user_id;

        if (mysql_stmt_bind_param(sessions_stmt, sessions_input) != 0 ||
            mysql_stmt_execute(sessions_stmt) != 0)
        {
            mysql_stmt_close(sessions_stmt);
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to revoke user sessions");
        }

        mysql_stmt_close(sessions_stmt);

        // Deactivate the user instead of permanently deleting the record.
        const char* deactivate_user_query =
            "UPDATE users SET is_active = FALSE WHERE user_id = ?";

        MYSQL_STMT* user_stmt = mysql_stmt_init(connection);

        if (user_stmt == nullptr)
        {
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to initialize user deactivation");
        }

        if (mysql_stmt_prepare(
            user_stmt,
            deactivate_user_query,
            static_cast<unsigned long>(strlen(deactivate_user_query))) != 0)
        {
            mysql_stmt_close(user_stmt);
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to prepare user deactivation");
        }

        MYSQL_BIND user_input[1]{};
        user_input[0].buffer_type = MYSQL_TYPE_LONG;
        user_input[0].buffer = &target_user_id;

        if (mysql_stmt_bind_param(user_stmt, user_input) != 0 ||
        mysql_stmt_execute(user_stmt) != 0)
        {
            std::cerr << "MySQL error: "
                    << mysql_stmt_error(user_stmt)
                    << std::endl;

            mysql_stmt_close(user_stmt);
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to deactivate user");
        }

        bool user_was_deactivated =
        mysql_stmt_affected_rows(user_stmt) > 0;

        mysql_stmt_close(user_stmt);

        if (mysql_query(connection, "COMMIT") != 0)
        {
            mysql_query(connection, "ROLLBACK");
            return crow::response(500, "Failed to complete user deactivation");
        }

        // Log user deactivation.
        if (user_was_deactivated)
        {
            logActivity(
                connection,
                user_id,
                0,
                "",
                "user_deactivation",
                full_name +
                " (Username: " + username + ")."
            );
        }

        return crow::response(200, "User deactivated successfully");
    });

    // Activate a user
    CROW_ROUTE(app, "/users/<int>/activate").methods(crow::HTTPMethod::POST)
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
        }

        if (role != "admin")
        {
            return crow::response(403, "Access denied");
        }

        if (target_user_id <= 0)
        {
            return crow::response(400, "Invalid user ID");
        }

        const char* query =
            "UPDATE users SET is_active = TRUE "
            "WHERE user_id = ? AND is_active = FALSE";
        
        // Retrieve the target user's full name and username.
        const char* select_query =
            "SELECT full_name, username FROM users WHERE user_id = ?";

        MYSQL_STMT* select_stmt = mysql_stmt_init(connection);

        if (select_stmt == nullptr)
        {
            return crow::response(500, "Failed to initialize user lookup");
        }

        if (mysql_stmt_prepare(
            select_stmt,
            select_query,
            static_cast<unsigned long>(strlen(select_query))) != 0)
        {
            mysql_stmt_close(select_stmt);
            return crow::response(500, "Failed to prepare user lookup");
        }

        MYSQL_BIND select_input[1]{};

        select_input[0].buffer_type = MYSQL_TYPE_LONG;
        select_input[0].buffer = &target_user_id;

        if (mysql_stmt_bind_param(select_stmt, select_input) != 0 ||
            mysql_stmt_execute(select_stmt) != 0)
        {
            mysql_stmt_close(select_stmt);
            return crow::response(500, "Failed to retrieve user");
        }

        char full_name_buffer[101]{};
        char username_buffer[51]{};

        unsigned long full_name_length = 0;
        unsigned long username_length = 0;

        MYSQL_BIND select_output[2]{};

        select_output[0].buffer_type = MYSQL_TYPE_STRING;
        select_output[0].buffer = full_name_buffer;
        select_output[0].buffer_length = sizeof(full_name_buffer) - 1;
        select_output[0].length = &full_name_length;

        select_output[1].buffer_type = MYSQL_TYPE_STRING;
        select_output[1].buffer = username_buffer;
        select_output[1].buffer_length = sizeof(username_buffer) - 1;
        select_output[1].length = &username_length;

        if (mysql_stmt_bind_result(select_stmt, select_output) != 0)
        {
            mysql_stmt_close(select_stmt);
            return crow::response(500, "Failed to read user details");
        }

        int fetch_result = mysql_stmt_fetch(select_stmt);

        mysql_stmt_close(select_stmt);

        if (fetch_result != 0)
        {
            if (fetch_result == MYSQL_NO_DATA)
            {
                return crow::response(404, "User not found");
            }

            return crow::response(500, "Failed to retrieve user details");
        }

        full_name_buffer[full_name_length] = '\0';
        username_buffer[username_length] = '\0';

        std::string full_name = full_name_buffer;
        std::string username = username_buffer;

        MYSQL_STMT* statement = mysql_stmt_init(connection);

        if (statement == nullptr)
        {
            return crow::response(500, "Failed to initialize activation statement");
        }

        if (mysql_stmt_prepare(
            statement,
            query,
            static_cast<unsigned long>(strlen(query))) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to prepare activation query");
        }

        MYSQL_BIND input_bind[1]{};

        input_bind[0].buffer_type = MYSQL_TYPE_LONG;
        input_bind[0].buffer = &target_user_id;

        if (mysql_stmt_bind_param(statement, input_bind) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to bind user ID");
        }

        if (mysql_stmt_execute(statement) != 0)
        {
            mysql_stmt_close(statement);
            return crow::response(500, "Failed to activate user");
        }

        my_ulonglong affected_rows = mysql_stmt_affected_rows(statement);

        mysql_stmt_close(statement);

        if (affected_rows == 0)
        {
            return crow::response(
                404,
                "User not found or account is already active"
            );
        }

        // Log activity.
        logActivity(
            connection,
            user_id,
            0,
            "",
            "user_activation",
            full_name +
            " (Username: " + username + ")."
        );

        return crow::response(200, "User activated successfully");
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

        if (mustChangePassword(connection, user_id))
        {
            return crow::response(403, "Password change required");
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
            "activity_logs.created_at, "
            "activity_logs.transaction_id, "
            "COALESCE(transaction_items.book_title, books.title), "
            "transaction_items.quantity "
            "FROM activity_logs "
            "JOIN users "
            "ON activity_logs.user_id = users.user_id "
            "LEFT JOIN transaction_items "
            "ON activity_logs.transaction_id = "
            "transaction_items.transaction_id "
            "LEFT JOIN books "
            "ON transaction_items.book_id = books.book_id "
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

            response[index]["transaction_id"] =
                row[6] ? std::stoi(row[6]) : 0;

            response[index]["sale_book_title"] =
                row[7] ? row[7] : "";

            response[index]["sale_quantity"] =
                row[8] ? std::stoi(row[8]) : 0;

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