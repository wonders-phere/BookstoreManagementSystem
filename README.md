# Bookstore Management System
A web-based bookstore management system designed to simplify and improve the management of bookstore operations, including book inventory, sales transactions, stock monitoring, user management and reporting.

The system provides a centralized platform for managing bookstore activities while ensuring that users can only access functionalities permitted by their assigned roles.

## KEY FEATURES

### 1. Authentication and Access Control
- Secure user login and logout.
- Role-based access control.
- Password change and password reset functionality.
- User session management.
- Forced password change when required.

### 2. Book and Inventory Management
- Add, view, update and manage books.
- Search for books using relevant information such as title, author and ISBN.
- Monitor available stock quantities.
- Set minimum stock levels.
- Identify books that require restocking.
- Restock existing books.
- Move books to trash, restore them or permanently delete them.

### 3. Sales Management
- Process sales involving multiple books.
- Automatically update inventory quantities after successful sales.
- Maintain records of completed transactions.
- View transaction history.

### 4. Reporting and Analytics
- Generate sales and inventory reports.
- Filter reports by date.
- Monitor stock levels.
- View sales information through charts and summaries.
- Generate daily stock reports.
- Print reports where supported.

### 5. User Management
- Create and manage user accounts.
- Assign roles to users.
- Update user information.
- Reset user passwords.
- Activate and deactivate accounts.

### 6. Activity Monitoring and Notifications
- Maintain activity logs for important system operations.
- Track user activities such as login, logout and password changes.
- Record book and inventory activities.
- Provide notifications for relevant stock conditions.
- Display system feedback through toast notifications.

## User Roles
The system supports three main user roles:

### Administrator
- Manages users and their accounts.
- Manages books and inventory and notification.
- Accesses reports and system settings.
- Accesses users' activities on the system

### Cashier
- Handles sales transactions.
- Views relevant book and transaction information.

### Storekeeper
- Manages book inventory.
- Monitors stock levels.
- Handles restocking activities.

Access to system functionalities is controlled according to the user's assigned role.

## Technology Stack
The system was developed using the following technologies:

**Frontend**
- HTML5
- CSS3
- JavaScript

**Backend**
- C++17
- Crow Framework

**Database**
- MySQL
- MariaDB Connector/C

**Networking and Security**
- Asio
- libsodium

**Development Tools**
- CMake
- Ninja
- vcpkg
- GCC (MinGW-w64 via MSYS2 UCRT64)
- Visual Studio Code
- Git and GitHub

## System Architecture
The application follows a client-server architecture.

1. **Frontend:** Provides the user interface through which users interact with the system.
2. **Backend:** Processes requests, performs application logic, handles authentication and communicates with the database.
3. **Database:** Stores information relating to users, books, transactions, inventory and system activities.

The frontend communicates with the C++ backend through HTTP requests, while the backend accesses the MySQL database using MariaDB Connector/C.

## Project Structure
The project is organized into separate directories for the frontend, backend, and database components.

```text
BookstoreManagementSystem/
│
├── backend/
│   ├── build/
│   ├── Include/
│   ├── src/
│   │   ├── formatting.h
│   │   └── main.cpp
│   ├── CMakeLists.txt
│   ├── README.md
│   └── tests/
│       ├── formatting_test.cpp
│       └── README.md
│
├── database/
│   └── schema.sql
│
├── docs/
│
├── frontend/
│   ├── css/
│   │   ├── activity.css
│   │   ├── books.css
│   │   ├── change-password.css
│   │   ├── dashboard.css
│   │   ├── login.css
│   │   ├── notifications.css
│   │   ├── reports.css
│   │   ├── settings.css
│   │   ├── style.css
│   │   ├── transactions.css
│   │   ├── trash.css
│   │   └── users.css
│   │
│   ├── js/
│   │   ├── activity.js
│   │   ├── app.js
│   │   ├── books.js
│   │   ├── change-password.js
│   │   ├── dashboard.js
│   │   ├── navigation.js
│   │   ├── notifications.js
│   │   ├── password-toggle.js
│   │   ├── reports.js
│   │   ├── settings.js
│   │   ├── toast.js
│   │   ├── transactions.js
│   │   ├── trash.js
│   │   └── users.js
│   │
│   ├── activity.html
│   ├── books.html
│   ├── change-password.html
│   ├── dashboard.html
│   ├── index.html
│   ├── notifications.html
│   ├── reports.html
│   ├── settings.html
│   ├── transactions.html
│   ├── trash.html
│   └── users.html
│
└── README.md
```


## Installation and Setup

### Prerequisites
Before setting up the application, ensure you have the following installed:

- GCC/MinGW-w64 through MSYS2 UCRT64.
- CMake (version 3.20 or later).
- Ninja.
- vcpkg.
- MySQL Server.
- Visual Studio Code or another suitable code editor.

### 1. Clone the Repository
git clone <repository-url>
cd BookstoreManagementSystem

### 2. Set Up the Database
- Start your MySQL Server.
- Create the database using the provided SQL schema in `database/schema.sql`.
- Configure the database credentials required by the backend.

### 3. Configure and Build the Backend
Follow the instructions in `backend/README.md` to install the required dependencies, configure CMake and compile the backend.

### 4. Configure the Environment Variable
The backend requires the 'BOOKSTORE_DB_PASSWORD' environment variable.

For PowerShell:
$env:BOOKSTORE_DB_PASSWORD = "your_database_password"

### 5. Run the Application
- Start the backend server using the instructions in `backend/README.md`.
- Serve the frontend using a local development server and access the application through your browser.

## Future Improvements
Potential areas for further development include:

### Reports and Analytics
- Enhance data visualization and analytics.
- Export reports into additional file formats.
- Make the admin reports page exclude the day's sales until the end-of-day time to improve data and report integrity.
- Add more reporting capabilities.

### Inventory and Activity Management
- Add an `is_deleted` column to the books table. This will allow books with existing transactions to be removed from the Trash page without affecting their transaction records.
- Clean up the Activity page by displaying only the month's or last 30 days' activity records, reducing the amount of content users have to scroll through.
- Add more inventory management capabilities.

### User and Transaction Management
- Integrate an emailing service to send temporary passwords or account activation links to new users.
- Add a dispute page where cashiers can request transaction reversals, subject to admin approval. This will be useful when customers return books after purchase.

### User Interface
- Improve the overall system UI.
- Add colours and formatting to make the system look and feel more lively.
- Make the dashboard more lively by displaying relevant and important information.

### General Improvements
- Improve system performance and security.

## Author
- **Name:** Wonder Sphere
- **GitHub:** [wonders-phere](https://github.com/wonders-phere)