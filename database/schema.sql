CREATE DATABASE IF NOT EXISTS bookstore_management;

USE bookstore_management;


-- Users
CREATE TABLE users (
    user_id INT AUTO_INCREMENT PRIMARY KEY,
    full_name VARCHAR(100) NOT NULL,
    username VARCHAR(50) NOT NULL UNIQUE,
    password_hash VARCHAR(255) NOT NULL,
    role ENUM('admin', 'cashier', 'storekeeper') NOT NULL,
    phone_number VARCHAR(20) NOT NULL,
    must_change_password BOOLEAN NOT NULL DEFAULT FALSE,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    is_active BOOLEAN NOT NULL DEFAULT TRUE;
);


-- Books
CREATE TABLE books (
    book_id INT AUTO_INCREMENT PRIMARY KEY,
    title VARCHAR(255) NOT NULL,
    author VARCHAR(255) NOT NULL,
    isbn VARCHAR(20) UNIQUE,
    category VARCHAR(100),
    price DECIMAL(10, 2) NOT NULL,
    cost_price DECIMAL(10, 2) NOT NULL DEFAULT 0.00,
    quantity INT NOT NULL DEFAULT 0,
    minimum_stock INT NOT NULL DEFAULT 5,
    is_deleted BOOLEAN NOT NULL DEFAULT FALSE
);


-- Sales transactions
CREATE TABLE transactions (
    transaction_id INT AUTO_INCREMENT PRIMARY KEY,
    user_id INT NOT NULL,
    transaction_date DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    total_amount DECIMAL(10, 2) NOT NULL,

    FOREIGN KEY (user_id) REFERENCES users(user_id)
);


-- Books contained in each transaction
CREATE TABLE transaction_items (
    transaction_item_id INT NOT NULL AUTO_INCREMENT,
    transaction_id INT NOT NULL,
    book_id INT NOT NULL,
    book_title VARCHAR(255) NULL,
    quantity INT NOT NULL,
    unit_price DECIMAL(10,2) NOT NULL,
    cost_price DECIMAL(10, 2) NULL,

    PRIMARY KEY (transaction_item_id),

    KEY idx_transaction_items_transaction_id (transaction_id),
    KEY idx_transaction_items_book_id (book_id),

    FOREIGN KEY (transaction_id)
        REFERENCES transactions(transaction_id),

    FOREIGN KEY (book_id)
        REFERENCES books(book_id)
);


-- System notifications
CREATE TABLE notifications (
    notification_id INT AUTO_INCREMENT PRIMARY KEY,
    book_id INT NULL,
    report_id INT NULL,
    message VARCHAR(255) NOT NULL,
    is_read BOOLEAN NOT NULL DEFAULT FALSE,
    created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,

    FOREIGN KEY (book_id)
        REFERENCES books(book_id),

    FOREIGN KEY (report_id)
        REFERENCES daily_stock_reports(report_id)
        ON DELETE CASCADE,

    CHECK (
        (book_id IS NOT NULL AND report_id IS NULL)
        OR
        (book_id IS NULL AND report_id IS NOT NULL)
    )
);

-- Stores daily sales reports generated at the configured end-of-day time
CREATE TABLE daily_stock_reports (
    report_id INT AUTO_INCREMENT PRIMARY KEY,
    report_message TEXT NOT NULL,
    is_read BOOLEAN NOT NULL DEFAULT FALSE,
    created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    report_date DATE NULL
);

-- Stores the contents of the daily report
CREATE TABLE daily_sales_report_items (
    item_id INT AUTO_INCREMENT PRIMARY KEY,
    report_id INT NOT NULL,
    book_id INT NULL,
    book_title VARCHAR(255) NOT NULL,
    copies_sold INT NOT NULL,
    unit_price DECIMAL(12, 2) NOT NULL,
    revenue DECIMAL(14, 2) NOT NULL,

    CONSTRAINT fk_sales_report
        FOREIGN KEY (report_id)
        REFERENCES daily_stock_reports(report_id)
        ON DELETE CASCADE
);

-- Session 
CREATE TABLE sessions (
    session_id INT AUTO_INCREMENT PRIMARY KEY,
    user_id INT NOT NULL,
    token VARCHAR(128) NOT NULL UNIQUE,
    expires_at DATETIME NOT NULL,
    FOREIGN KEY (user_id) REFERENCES users(user_id)
);

-- Activity logs
CREATE TABLE activity_logs (
    activity_id INT AUTO_INCREMENT PRIMARY KEY,
    transaction_id INT NULL,
    user_id INT NOT NULL,
    book_id INT NULL,
    book_title VARCHAR(255) NULL,
    activity_type VARCHAR(50) NOT NULL,
    description VARCHAR(255) NOT NULL,
    created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,

    INDEX idx_activity_logs_transaction_id (transaction_id),

    FOREIGN KEY (user_id)
        REFERENCES users(user_id)
);

-- Shared Notification by users

CREATE TABLE user_notification_status (
    notification_id INT NOT NULL,
    user_id INT NOT NULL,
    is_read TINYINT(1) NOT NULL DEFAULT 0,
    read_at DATETIME NULL DEFAULT NULL,

    PRIMARY KEY (notification_id, user_id),

    FOREIGN KEY (notification_id)
        REFERENCES notifications(notification_id)
        ON DELETE CASCADE,

    FOREIGN KEY (user_id)
        REFERENCES users(user_id)
        ON DELETE CASCADE
);