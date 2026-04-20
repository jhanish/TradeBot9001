#pragma once

#include "core/trading_engine.h"

#include <httplib.h>
#include <thread>
#include <atomic>
#include <string>

class WebServer {
public:
    WebServer(TradingEngine* engine);
    ~WebServer();

    bool start(const std::string& host, int port);
    void stop();
    bool is_running() const;

private:
    void setup_routes();
    std::string generate_main_page();
    std::string generate_css();
    std::string generate_javascript();

    // API handlers
    void handle_get_stocks(const httplib::Request& req, httplib::Response& res);
    void handle_add_stock(const httplib::Request& req, httplib::Response& res);
    void handle_remove_stock(const httplib::Request& req, httplib::Response& res);
    void handle_buy(const httplib::Request& req, httplib::Response& res);
    void handle_sell(const httplib::Request& req, httplib::Response& res);
    void handle_get_orders(const httplib::Request& req, httplib::Response& res);
    void handle_get_positions(const httplib::Request& req, httplib::Response& res);
    void handle_get_account(const httplib::Request& req, httplib::Response& res);
    void handle_get_settings(const httplib::Request& req, httplib::Response& res);
    void handle_update_settings(const httplib::Request& req, httplib::Response& res);

    TradingEngine* engine_;
    httplib::Server server_;
    std::thread server_thread_;
    std::atomic<bool> running_{false};
}