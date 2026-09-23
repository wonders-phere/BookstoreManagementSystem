#include "crow.h"

int main()
{
    crow::SimpleApp app;

    CROW_ROUTE(app, "/")([]()
    {
        return "Library Management System Backend";
    });

    app.port(18080).multithreaded().run();
}