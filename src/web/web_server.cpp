#include "web/web_server.h"
#include "core/config.h"

#include <nlohmann/json.hpp>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <ctime>
#include <chrono>

using json = nlohmann::json;

WebServer::WebServer(TradingEngine* engine)
    : engine_(engine)
{
}

WebServer::~WebServer() {
    stop();
}

bool WebServer::start(const std::string& host, int port) {
    setup_routes();

    running_ = true;
    server_thread_ = std::thread([this, host, port]() {
        std::cout << "[WebServer] Starting on http://" << host << ":" << port << std::endl;
        if (!server_.listen(host.c_str(), port)) {
            std::cerr << "[WebServer] Failed to start on " << host << ":" << port << std::endl;
            running_ = false;
        }
    });

    // Give the server a moment to start
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    return running_;
}

void WebServer::stop() {
    if (running_) {
        running_ = false;
        server_.stop();
        if (server_thread_.joinable()) {
            server_thread_.join();
        }
        std::cout << "[WebServer] Stopped" << std::endl;
    }
}

bool WebServer::is_running() const {
    return running_;
}

void WebServer::setup_routes() {
    // Main page
    server_.Get("/", [this](const httplib::Request& req, httplib::Response& res) {
        res.set_content(generate_main_page(), "text/html");
    });

    // CSS
    server_.Get("/style.css", [this](const httplib::Request& req, httplib::Response& res) {
        res.set_content(generate_css(), "text/css");
    });

    // JavaScript
    server_.Get("/app.js", [this](const httplib::Request& req, httplib::Response& res) {
        res.set_content(generate_javascript(), "application/javascript");
    });

    // API: Get all stocks
    server_.Get("/api/stocks", [this](const httplib::Request& req, httplib::Response& res) {
        handle_get_stocks(req, res);
    });

    // API: Add stock
    server_.Post("/api/stocks/add", [this](const httplib::Request& req, httplib::Response& res) {
        handle_add_stock(req, res);
    });

    // API: Remove stock
    server_.Post("/api/stocks/remove", [this](const httplib::Request& req, httplib::Response& res) {
        handle_remove_stock(req, res);
    });

    // API: Buy
    server_.Post("/api/buy", [this](const httplib::Request& req, httplib::Response& res) {
        handle_buy(req, res);
    });

    // API: Sell
    server_.Post("/api/sell", [this](const httplib::Request& req, httplib::Response& res) {
        handle_sell(req, res);
    });

    // API: Get orders
    server_.Get("/api/orders", [this](const httplib::Request& req, httplib::Response& res) {
        handle_get_orders(req, res);
    });

    // API: Get positions
    server_.Get("/api/positions", [this](const httplib::Request& req, httplib::Response& res) {
        handle_get_positions(req, res);
    });

    // API: Get account info
    server_.Get("/api/account", [this](const httplib::Request& req, httplib::Response& res) {
        handle_get_account(req, res);
    });

    // API: Get settings
    server_.Get("/api/settings", [this](const httplib::Request& req, httplib::Response& res) {
        handle_get_settings(req, res);
    });

    // API: Update settings
    server_.Post("/api/settings", [this](const httplib::Request& req, httplib::Response& res) {
        handle_update_settings(req, res);
    });
}

// ─── API Handlers ──────────────────────────────────────────

void WebServer::handle_get_stocks(const httplib::Request& req, httplib::Response& res) {
    auto scanner = engine_->get_scanner();
    if (!scanner) {
        res.status = 500;
        res.set_content("{\"error\":\"Scanner not available\"}", "application/json");
        return;
    }

    auto stocks = scanner->get_all_stock_data();
    auto positions = engine_->get_positions();

    json j = json::array();
    for (auto& s : stocks) {
        json stock;
        stock["symbol"] = s.symbol;
        stock["last_price"] = std::round(s.last_price * 100.0) / 100.0;
        stock["bid_price"] = std::round(s.bid_price * 100.0) / 100.0;
        stock["ask_price"] = std::round(s.ask_price * 100.0) / 100.0;
        stock["change"] = std::round(s.change * 100.0) / 100.0;
        stock["change_pct"] = std::round(s.change_pct * 100.0) / 100.0;
        stock["volume"] = s.volume;

        // Include position info
        auto pit = positions.find(s.symbol);
        if (pit != positions.end() && pit->second.quantity != 0) {
            stock["position_qty"] = pit->second.quantity;
            stock["position_avg_cost"] = std::round(pit->second.average_cost * 100.0) / 100.0;
            stock["position_pnl"] = std::round(pit->second.unrealized_pnl * 100.0) / 100.0;
            stock["position_value"] = std::round(pit->second.market_value() * 100.0) / 100.0;
        } else {
            stock["position_qty"] = 0;
            stock["position_avg_cost"] = 0.0;
            stock["position_pnl"] = 0.0;
            stock["position_value"] = 0.0;
        }

        j.push_back(stock);
    }

    res.set_content(j.dump(), "application/json");
}

void WebServer::handle_add_stock(const httplib::Request& req, httplib::Response& res) {
    try {
        json body = json::parse(req.body);
        std::string symbol = body.value("symbol", "");

        if (symbol.empty()) {
            res.status = 400;
            res.set_content("{\"error\":\"Symbol is required\"}", "application/json");
            return;
        }

        // Uppercase
        std::transform(symbol.begin(), symbol.end(), symbol.begin(), ::toupper);

        engine_->get_scanner()->add_symbol(symbol);
        Config::instance().add_to_watchlist(symbol);
        Config::instance().save("");

        json resp;
        resp["success"] = true;
        resp["message"] = "Added " + symbol;
        res.set_content(resp.dump(), "application/json");
    }
    catch (const std::exception& e) {
        res.status = 400;
        json resp;
        resp["error"] = std::string("Invalid request: ") + e.what();
        res.set_content(resp.dump(), "application/json");
    }
}

void WebServer::handle_remove_stock(const httplib::Request& req, httplib::Response& res) {
    try {
        json body = json::parse(req.body);
        std::string symbol = body.value("symbol", "");

        if (symbol.empty()) {
            res.status = 400;
            res.set_content("{\"error\":\"Symbol is required\"}", "application/json");
            return;
        }

        std::transform(symbol.begin(), symbol.end(), symbol.begin(), ::toupper);

        engine_->get_scanner()->remove_symbol(symbol);
        Config::instance().remove_from_watchlist(symbol);
        Config::instance().save("");

        json resp;
        resp["success"] = true;
        resp["message"] = "Removed " + symbol;
        res.set_content(resp.dump(), "application/json");
    }
    catch (const std::exception& e) {
        res.status = 400;
        json resp;
        resp["error"] = std::string("Invalid request: ") + e.what();
        res.set_content(resp.dump(), "application/json");
    }
}

void WebServer::handle_buy(const httplib::Request& req, httplib::Response& res) {
    try {
        json body = json::parse(req.body);
        std::string symbol = body.value("symbol", "");
        int quantity = body.value("quantity", 0);

        if (symbol.empty() || quantity <= 0) {
            res.status = 400;
            res.set_content("{\"error\":\"Valid symbol and quantity > 0 required\"}", "application/json");
            return;
        }

        std::transform(symbol.begin(), symbol.end(), symbol.begin(), ::toupper);

        uint64_t order_id = engine_->buy_market(symbol, quantity);

        json resp;
        if (order_id > 0) {
            resp["success"] = true;
            resp["order_id"] = order_id;
            resp["message"] = "Buy order placed for " + std::to_string(quantity) + " " + symbol;
        } else {
            resp["success"] = false;
            resp["message"] = "Failed to place buy order";
        }
        res.set_content(resp.dump(), "application/json");
    }
    catch (const std::exception& e) {
        res.status = 400;
        json resp;
        resp["error"] = std::string("Invalid request: ") + e.what();
        res.set_content(resp.dump(), "application/json");
    }
}

void WebServer::handle_sell(const httplib::Request& req, httplib::Response& res) {
    try {
        json body = json::parse(req.body);
        std::string symbol = body.value("symbol", "");
        int quantity = body.value("quantity", 0);

        if (symbol.empty() || quantity <= 0) {
            res.status = 400;
            res.set_content("{\"error\":\"Valid symbol and quantity > 0 required\"}", "application/json");
            return;
        }

        std::transform(symbol.begin(), symbol.end(), symbol.begin(), ::toupper);

        uint64_t order_id = engine_->sell_market(symbol, quantity);

        json resp;
        if (order_id > 0) {
            resp["success"] = true;
            resp["order_id"] = order_id;
            resp["message"] = "Sell order placed for " + std::to_string(quantity) + " " + symbol;
        } else {
            resp["success"] = false;
            resp["message"] = "Failed to place sell order";
        }
        res.set_content(resp.dump(), "application/json");
    }
    catch (const std::exception& e) {
        res.status = 400;
        json resp;
        resp["error"] = std::string("Invalid request: ") + e.what();
        res.set_content(resp.dump(), "application/json");
    }
}

void WebServer::handle_get_orders(const httplib::Request& req, httplib::Response& res) {
    auto orders = engine_->get_order_history();

    json j = json::array();
    for (auto& o : orders) {
        json order;
        order["id"] = o.id;
        order["symbol"] = o.symbol;
        order["side"] = o.side_str();
        order["type"] = o.type_str();
        order["quantity"] = o.quantity;
        order["filled_quantity"] = o.filled_quantity;
        order["fill_price"] = std::round(o.fill_price * 100.0) / 100.0;
        order["status"] = o.status_str();
        order["message"] = o.status_message;

        auto time_t = std::chrono::system_clock::to_time_t(o.created_at);
        std::stringstream ss;
        ss << std::put_time(std::localtime(&time_t), "%Y-%m-%d %H:%M:%S");
        order["created_at"] = ss.str();

        j.push_back(order);
    }

    res.set_content(j.dump(), "application/json");
}

void WebServer::handle_get_positions(const httplib::Request& req, httplib::Response& res) {
    auto positions = engine_->get_positions();

    json j = json::array();
    for (auto& [sym, pos] : positions) {
        if (pos.quantity == 0) continue;

        json p;
        p["symbol"] = pos.symbol;
        p["quantity"] = pos.quantity;
        p["average_cost"] = std::round(pos.average_cost * 100.0) / 100.0;
        p["current_price"] = std::round(pos.current_price * 100.0) / 100.0;
        p["market_value"] = std::round(pos.market_value() * 100.0) / 100.0;
        p["unrealized_pnl"] = std::round(pos.unrealized_pnl * 100.0) / 100.0;
        p["realized_pnl"] = std::round(pos.realized_pnl * 100.0) / 100.0;
        j.push_back(p);
    }

    res.set_content(j.dump(), "application/json");
}

void WebServer::handle_get_account(const httplib::Request& req, httplib::Response& res) {
    json j;
    j["cash"] = std::round(engine_->get_account_cash() * 100.0) / 100.0;
    j["total_value"] = std::round(engine_->get_account_value() * 100.0) / 100.0;
    j["connected"] = engine_->is_connected();

    auto cfg = Config::instance().get();
    j["broker_type"] = cfg.broker_type;
    j["scan_interval"] = cfg.scan_interval_seconds;

    res.set_content(j.dump(), "application/json");
}

void WebServer::handle_get_settings(const httplib::Request& req, httplib::Response& res) {
    auto cfg = Config::instance().get();

    json j;
    j["scan_interval_seconds"] = cfg.scan_interval_seconds;
    j["default_quantity"] = cfg.default_quantity;
    j["broker_type"] = cfg.broker_type;
    j["ib_host"] = cfg.ib_host;
    j["ib_port"] = cfg.ib_port;
    j["web_port"] = cfg.web_port;

    res.set_content(j.dump(), "application/json");
}

void WebServer::handle_update_settings(const httplib::Request& req, httplib::Response& res) {
    try {
        json body = json::parse(req.body);
        auto cfg = Config::instance().get();

        if (body.contains("scan_interval_seconds")) {
            cfg.scan_interval_seconds = body["scan_interval_seconds"].get<int>();
            if (engine_->get_scanner()) {
                engine_->get_scanner()->set_scan_interval(cfg.scan_interval_seconds);
            }
        }
        if (body.contains("default_quantity")) {
            cfg.default_quantity = body["default_quantity"].get<int>();
        }

        Config::instance().set(cfg);
        Config::instance().save("");

        json resp;
        resp["success"] = true;
        resp["message"] = "Settings updated";
        res.set_content(resp.dump(), "application/json");
    }
    catch (const std::exception& e) {
        res.status = 400;
        json resp;
        resp["error"] = std::string("Invalid request: ") + e.what();
        res.set_content(resp.dump(), "application/json");
    }
}

// ─── HTML Generation ──────────────────────────────────────

std::string WebServer::generate_main_page() {
    return R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Trading Service</title>
    <link rel="stylesheet" href="/style.css">
</head>
<body>
    <div class="container">
        <!-- Header -->
        <header class="header">
            <h1>&#128200; Trading Service</h1>
            <div class="header-info">
                <span id="connection-status" class="status-badge disconnected">Disconnected</span>
                <span id="broker-type" class="broker-badge">---</span>
            </div>
        </header>

        <!-- Account Summary -->
        <div class="account-panel">
            <div class="account-card">
                <div class="account-label">Cash</div>
                <div class="account-value" id="account-cash">\$0.00</div>
            </div>
            <div class="account-card">
                <div class="account-label">Total Value</div>
                <div class="account-value" id="account-value">\$0.00</div>
            </div>
            <div class="account-card">
                <div class="account-label">Positions Value</div>
                <div class="account-value" id="positions-value">\$0.00</div>
            </div>
            <div class="account-card">
                <div class="account-label">Scan Interval</div>
                <div class="account-value" id="scan-interval">15s</div>
            </div>
        </div>

        <!-- Tabs -->
        <div class="tabs">
            <button class="tab active" onclick="switchTab('watchlist')">Watchlist</button>
            <button class="tab" onclick="switchTab('positions')">Positions</button>
            <button class="tab" onclick="switchTab('orders')">Order History</button>
            <button class="tab" onclick="switchTab('settings')">Settings</button>
        </div>

        <!-- Watchlist Tab -->
        <div id="tab-watchlist" class="tab-content active">
            <!-- Add Stock -->
            <div class="add-stock-bar">
                <input type="text" id="new-symbol" placeholder="Enter ticker symbol (e.g., AAPL)"
                       onkeypress="if(event.key==='Enter') addStock()">
                <button class="btn btn-primary" onclick="addStock()">+ Add Stock</button>
                <div class="quantity-control">
                    <label>Default Qty:</label>
                    <input type="number" id="default-quantity" value="1" min="1" max="10000"
                           onchange="updateDefaultQty()">
                </div>
            </div>

            <!-- Stock Table -->
            <div class="table-container">
                <table class="stock-table">
                    <thead>
                        <tr>
                            <th>Symbol</th>
                            <th>Last Price</th>
                            <th>Bid</th>
                            <th>Ask</th>
                            <th>Change</th>
                            <th>Change %</th>
                            <th>Position</th>
                            <th>P&amp;L</th>
                            <th>Qty</th>
                            <th>Actions</th>
                        </tr>
                    </thead>
                    <tbody id="stock-table-body">
                        <tr>
                            <td colspan="10" class="loading">Loading...</td>
                        </tr>
                    </tbody>
                </table>
            </div>
        </div>

        <!-- Positions Tab -->
        <div id="tab-positions" class="tab-content">
            <div class="table-container">
                <table class="stock-table">
                    <thead>
                        <tr>
                            <th>Symbol</th>
                            <th>Quantity</th>
                            <th>Avg Cost</th>
                            <th>Current Price</th>
                            <th>Market Value</th>
                            <th>Unrealized P&amp;L</th>
                            <th>Realized P&amp;L</th>
                        </tr>
                    </thead>
                    <tbody id="positions-table-body">
                        <tr>
                            <td colspan="7" class="loading">No positions</td>
                        </tr>
                    </tbody>
                </table>
            </div>
        </div>

        <!-- Orders Tab -->
        <div id="tab-orders" class="tab-content">
            <div class="table-container">
                <table class="stock-table">
                    <thead>
                        <tr>
                            <th>ID</th>
                            <th>Time</th>
                            <th>Symbol</th>
                            <th>Side</th>
                            <th>Type</th>
                            <th>Qty</th>
                            <th>Filled</th>
                            <th>Fill Price</th>
                            <th>Status</th>
                            <th>Message</th>
                        </tr>
                    </thead>
                    <tbody id="orders-table-body">
                        <tr>
                            <td colspan="10" class="loading">No orders</td>
                        </tr>
                    </tbody>
                </table>
            </div>
        </div>

        <!-- Settings Tab -->
        <div id="tab-settings" class="tab-content">
            <div class="settings-panel">
                <h3>Settings</h3>
                <div class="setting-row">
                    <label>Scan Interval (seconds):</label>
                    <input type="number" id="setting-scan-interval" value="15" min="1" max="300">
                </div>
                <div class="setting-row">
                    <label>Default Order Quantity:</label>
                    <input type="number" id="setting-default-qty" value="1" min="1" max="10000">
                </div>
                <div class="setting-row">
                    <button class="btn btn-primary" onclick="saveSettings()">Save Settings</button>
                </div>
            </div>
        </div>

        <!-- Notification area -->
        <div id="notification" class="notification hidden"></div>

        <!-- Footer -->
        <footer class="footer">
            <p>Trading Service v1.0 | Data refreshes every <span id="refresh-rate">5</span>s | 
               <span id="last-update">Never</span></p>
        </footer>
    </div>

    <script src="/app.js"></script>
</body>
</html>
)HTML";
}

std::string WebServer::generate_css() {
    return R"CSS(
* {
    margin: 0;
    padding: 0;
    box-sizing: border-box;
}

body {
    font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, Oxygen, Ubuntu, sans-serif;
    background-color: #0d1117;
    color: #c9d1d9;
    min-height: 100vh;
}

.container {
    max-width: 1400px;
    margin: 0 auto;
    padding: 20px;
}

/* Header */
.header {
    display: flex;
    justify-content: space-between;
    align-items: center;
    padding: 20px 0;
    border-bottom: 1px solid #21262d;
    margin-bottom: 20px;
}

.header h1 {
    font-size: 24px;
    color: #f0f6fc;
}

.header-info {
    display: flex;
    gap: 10px;
    align-items: center;
}

.status-badge {
    padding: 4px 12px;
    border-radius: 12px;
    font-size: 12px;
    font-weight: 600;
}

.status-badge.connected {
    background-color: #1a7f37;
    color: #ffffff;
}

.status-badge.disconnected {
    background-color: #da3633;
    color: #ffffff;
}

.broker-badge {
    padding: 4px 12px;
    border-radius: 12px;
    font-size: 12px;
    font-weight: 600;
    background-color: #1f6feb;
    color: #ffffff;
}

/* Account Panel */
.account-panel {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
    gap: 15px;
    margin-bottom: 20px;
}

.account-card {
    background-color: #161b22;
    border: 1px solid #21262d;
    border-radius: 8px;
    padding: 16px;
    text-align: center;
}

.account-label {
    font-size: 12px;
    color: #8b949e;
    text-transform: uppercase;
    letter-spacing: 1px;
    margin-bottom: 8px;
}

.account-value {
    font-size: 22px;
    font-weight: 700;
    color: #f0f6fc;
}

/* Tabs */
.tabs {
    display: flex;
    gap: 4px;
    margin-bottom: 20px;
    border-bottom: 1px solid #21262d;
    padding-bottom: 0;
}

.tab {
    padding: 10px 20px;
    background: none;
    border: none;
    color: #8b949e;
    cursor: pointer;
    font-size: 14px;
    font-weight: 500;
    border-bottom: 2px solid transparent;
    transition: all 0.2s;
}

.tab:hover {
    color: #c9d1d9;
}

.tab.active {
    color: #f0f6fc;
    border-bottom-color: #1f6feb;
}

.tab-content {
    display: none;
}

.tab-content.active {
    display: block;
}

/* Add Stock Bar */
.add-stock-bar {
    display: flex;
    gap: 10px;
    align-items: center;
    margin-bottom: 20px;
    flex-wrap: wrap;
}

.add-stock-bar input[type="text"] {
    padding: 8px 14px;
    background-color: #0d1117;
    border: 1px solid #30363d;
    border-radius: 6px;
    color: #c9d1d9;
    font-size: 14px;
    width: 280px;
}

.add-stock-bar input[type="text"]:focus {
    outline: none;
    border-color: #1f6feb;
    box-shadow: 0 0 0 3px rgba(31, 111, 235, 0.3);
}

.quantity-control {
    display: flex;
    align-items: center;
    gap: 6px;
    margin-left: auto;
}

.quantity-control label {
    font-size: 13px;
    color: #8b949e;
}

.quantity-control input {
    width: 80px;
    padding: 6px 10px;
    background-color: #0d1117;
    border: 1px solid #30363d;
    border-radius: 6px;
    color: #c9d1d9;
    font-size: 14px;
    text-align: center;
}

/* Buttons */
.btn {
    padding: 8px 16px;
    border: none;
    border-radius: 6px;
    cursor: pointer;
    font-size: 13px;
    font-weight: 600;
    transition: all 0.15s;
}

.btn-primary {
    background-color: #1f6feb;
    color: #ffffff;
}

.btn-primary:hover {
    background-color: #388bfd;
}

.btn-buy {
    background-color: #1a7f37;
    color: #ffffff;
    min-width: 60px;
}

.btn-buy:hover {
    background-color: #2ea043;
}

.btn-sell {
    background-color: #da3633;
    color: #ffffff;
    min-width: 60px;
}

.btn-sell:hover {
    background-color: #f85149;
}

.btn-remove {
    background-color: #30363d;
    color: #f85149;
    font-size: 11px;
    padding: 4px 8px;
}

.btn-remove:hover {
    background-color: #da3633;
    color: #ffffff;
}

/* Tables */
.table-container {
    overflow-x: auto;
    border: 1px solid #21262d;
    border-radius: 8px;
}

.stock-table {
    width: 100%;
    border-collapse: collapse;
}

.stock-table thead th {
    background-color: #161b22;
    padding: 12px 14px;
    text-align: left;
    font-size: 12px;
    font-weight: 600;
    color: #8b949e;
    text-transform: uppercase;
    letter-spacing: 0.5px;
    border-bottom: 1px solid #21262d;
    white-space: nowrap;
}

.stock-table tbody td {
    padding: 10px 14px;
    border-bottom: 1px solid #21262d;
    font-size: 14px;
    white-space: nowrap;
}

.stock-table tbody tr:hover {
    background-color: #161b22;
}

.stock-table tbody tr:last-child td {
    border-bottom: none;
}

.symbol-cell {
    font-weight: 700;
    color: #58a6ff;
    font-size: 15px;
}

.price-cell {
    font-weight: 600;
    font-family: 'SF Mono', Consolas, monospace;
}

.positive {
    color: #3fb950;
}

.negative {
    color: #f85149;
}

.neutral {
    color: #8b949e;
}

.loading {
    text-align: center;
    padding: 30px;
    color: #8b949e;
}

/* Actions cell */
.actions-cell {
    display: flex;
    gap: 4px;
    align-items: center;
}

.actions-cell input[type="number"] {
    width: 65px;
    padding: 4px 6px;
    background-color: #0d1117;
    border: 1px solid #30363d;
    border-radius: 4px;
    color: #c9d1d9;
    font-size: 13px;
    text-align: center;
}

/* Settings */
.settings-panel {
    background-color: #161b22;
    border: 1px solid #21262d;
    border-radius: 8px;
    padding: 24px;
    max-width: 500px;
}

.settings-panel h3 {
    margin-bottom: 20px;
    color: #f0f6fc;
}

.setting-row {
    display: flex;
    align-items: center;
    gap: 12px;
    margin-bottom: 16px;
}

.setting-row label {
    min-width: 200px;
    font-size: 14px;
    color: #c9d1d9;
}

.setting-row input {
    padding: 8px 12px;
    background-color: #0d1117;
    border: 1px solid #30363d;
    border-radius: 6px;
    color: #c9d1d9;
    font-size: 14px;
    width: 120px;
}

/* Notifications */
.notification {
    position: fixed;
    top: 20px;
    right: 20px;
    padding: 12px 20px;
    border-radius: 8px;
    font-size: 14px;
    font-weight: 500;
    z-index: 1000;
    transition: all 0.3s;
    max-width: 400px;
}

.notification.hidden {
    display: none;
}

.notification.success {
    background-color: #1a7f37;
    color: #ffffff;
    border: 1px solid #2ea043;
}

.notification.error {
    background-color: #da3633;
    color: #ffffff;
    border: 1px solid #f85149;
}

.notification.info {
    background-color: #1f6feb;
    color: #ffffff;
    border: 1px solid #388bfd;
}

/* Footer */
.footer {
    margin-top: 30px;
    padding-top: 15px;
    border-top: 1px solid #21262d;
    text-align: center;
    font-size: 12px;
    color: #484f58;
}

/* Responsive */
@media (max-width: 768px) {
    .header {
        flex-direction: column;
        gap: 10px;
    }

    .add-stock-bar {
        flex-direction: column;
        align-items: stretch;
    }

    .add-stock-bar input[type="text"] {
        width: 100%;
    }

    .quantity-control {
        margin-left: 0;
    }

    .account-panel {
        grid-template-columns: repeat(2, 1fr);
    }
}
)CSS";
}

std::string WebServer::generate_javascript() {
    return R"JS(
// ─── State ──────────────────────────────────
let defaultQuantity = 1;
let refreshInterval = 5000; // UI refresh interval in ms
let refreshTimer = null;

// ─── Initialization ─────────────────────────
document.addEventListener('DOMContentLoaded', () => {
    loadSettings();
    refreshAll();
    startAutoRefresh();
});

function startAutoRefresh() {
    if (refreshTimer) clearInterval(refreshTimer);
    refreshTimer = setInterval(refreshAll, refreshInterval);
    document.getElementById('refresh-rate').textContent = (refreshInterval / 1000);
}

function refreshAll() {
    fetchStocks();
    fetchAccount();
    fetchPositions();
    fetchOrders();
    updateTimestamp();
}

function updateTimestamp() {
    const now = new Date();
    document.getElementById('last-update').textContent = 
        'Last update: ' + now.toLocaleTimeString();
}

// ─── Tab Switching ──────────────────────────
function switchTab(tabName) {
    document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
    document.querySelectorAll('.tab-content').forEach(t => t.classList.remove('active'));

    event.target.classList.add('active');
    document.getElementById('tab-' + tabName).classList.add('active');
}

// ─── Notifications ──────────────────────────
function showNotification(message, type = 'info') {
    const el = document.getElementById('notification');
    el.textContent = message;
    el.className = 'notification ' + type;

    setTimeout(() => {
        el.className = 'notification hidden';
    }, 4000);
}

// ─── API Calls ──────────────────────────────

async function fetchStocks() {
    try {
        const response = await fetch('/api/stocks');
        const stocks = await response.json();
        renderStockTable(stocks);
    } catch (e) {
        console.error('Error fetching stocks:', e);
    }
}

async function fetchAccount() {
    try {
        const response = await fetch('/api/account');
        const data = await response.json();

        document.getElementById('account-cash').textContent = formatMoney(data.cash);
        document.getElementById('account-value').textContent = formatMoney(data.total_value);
        document.getElementById('scan-interval').textContent = data.scan_interval + 's';

        const statusEl = document.getElementById('connection-status');
        if (data.connected) {
            statusEl.textContent = 'Connected';
            statusEl.className = 'status-badge connected';
        } else {
            statusEl.textContent = 'Disconnected';
            statusEl.className = 'status-badge disconnected';
        }

        document.getElementById('broker-type').textContent = data.broker_type.toUpperCase();
    } catch (e) {
        console.error('Error fetching account:', e);
    }
}

async function fetchPositions() {
    try {
        const response = await fetch('/api/positions');
        const positions = await response.json();
        renderPositionsTable(positions);

        let totalPosValue = 0;
        positions.forEach(p => totalPosValue += p.market_value);
        document.getElementById('positions-value').textContent = formatMoney(totalPosValue);
    } catch (e) {
        console.error('Error fetching positions:', e);
    }
}

async function fetchOrders() {
    try {
        const response = await fetch('/api/orders');
        const orders = await response.json();
        renderOrdersTable(orders);
    } catch (e) {
        console.error('Error fetching orders:', e);
    }
}

async function loadSettings() {
    try {
        const response = await fetch('/api/settings');
        const settings = await response.json();
        defaultQuantity = settings.default_quantity || 1;
        document.getElementById('default-quantity').value = defaultQuantity;
        document.getElementById('setting-scan-interval').value = settings.scan_interval_seconds;
        document.getElementById('setting-default-qty').value = settings.default_quantity;
    } catch (e) {
        console.error('Error loading settings:', e);
    }
}

// ─── Stock Actions ──────────────────────────

async function addStock() {
    const input = document.getElementById('new-symbol');
    const symbol = input.value.trim().toUpperCase();

    if (!symbol) {
        showNotification('Please enter a symbol', 'error');
        return;
    }

    if (!/^[A-Z]{1,10}$/.test(symbol)) {
        showNotification('Invalid symbol format', 'error');
        return;
    }

    try {
        const response = await fetch('/api/stocks/add', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ symbol: symbol })
        });
        const data = await response.json();

        if (data.success) {
            showNotification('Added ' + symbol, 'success');
            input.value = '';
            fetchStocks();
        } else {
            showNotification(data.error || 'Failed to add stock', 'error');
        }
    } catch (e) {
        showNotification('Error adding stock: ' + e.message, 'error');
    }
}

async function removeStock(symbol) {
    if (!confirm('Remove ' + symbol + ' from watchlist?')) return;

    try {
        const response = await fetch('/api/stocks/remove', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ symbol: symbol })
        });
        const data = await response.json();

        if (data.success) {
            showNotification('Removed ' + symbol, 'info');
            fetchStocks();
        } else {
            showNotification(data.error || 'Failed to remove stock', 'error');
        }
    } catch (e) {
        showNotification('Error removing stock: ' + e.message, 'error');
    }
}

async function buyStock(symbol) {
    const qtyInput = document.getElementById('qty-' + symbol);
    const quantity = parseInt(qtyInput ? qtyInput.value : defaultQuantity);

    if (!quantity || quantity <= 0) {
        showNotification('Enter a valid quantity', 'error');
        return;
    }

    try {
        const response = await fetch('/api/buy', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ symbol: symbol, quantity: quantity })
        });
        const data = await response.json();

        if (data.success) {
            showNotification('BUY ' + quantity + ' ' + symbol + ' - Order #' + data.order_id, 'success');
            setTimeout(refreshAll, 500);
        } else {
            showNotification(data.message || 'Buy failed', 'error');
        }
    } catch (e) {
        showNotification('Error placing buy: ' + e.message, 'error');
    }
}

async function sellStock(symbol) {
    const qtyInput = document.getElementById('qty-' + symbol);
    const quantity = parseInt(qtyInput ? qtyInput.value : defaultQuantity);

    if (!quantity || quantity <= 0) {
        showNotification('Enter a valid quantity', 'error');
        return;
    }

    try {
        const response = await fetch('/api/sell', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ symbol: symbol, quantity: quantity })
        });
        const data = await response.json();

        if (data.success) {
            showNotification('SELL ' + quantity + ' ' + symbol + ' - Order #' + data.order_id, 'success');
            setTimeout(refreshAll, 500);
        } else {
            showNotification(data.message || 'Sell failed', 'error');
        }
    } catch (e) {
        showNotification('Error placing sell: ' + e.message, 'error');
    }
}

async function saveSettings() {
    const scanInterval = parseInt(document.getElementById('setting-scan-interval').value);
    const defaultQty = parseInt(document.getElementById('setting-default-qty').value);

    try {
        const response = await fetch('/api/settings', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({
                scan_interval_seconds: scanInterval,
                default_quantity: defaultQty
            })
        });
        const data = await response.json();

        if (data.success) {
            defaultQuantity = defaultQty;
            document.getElementById('default-quantity').value = defaultQty;
            showNotification('Settings saved', 'success');
        } else {
            showNotification('Failed to save settings', 'error');
        }
    } catch (e) {
        showNotification('Error saving settings: ' + e.message, 'error');
    }
}

function updateDefaultQty() {
    defaultQuantity = parseInt(document.getElementById('default-quantity').value) || 1;
}

// ─── Rendering ──────────────────────────────

function renderStockTable(stocks) {
    const tbody = document.getElementById('stock-table-body');

    if (stocks.length === 0) {
        tbody.innerHTML = '<tr><td colspan="10" class="loading">No stocks in watchlist. Add one above!</td></tr>';
        return;
    }

    let html = '';
    stocks.forEach(s => {
        const changeClass = s.change > 0 ? 'positive' : s.change < 0 ? 'negative' : 'neutral';
        const changeSign = s.change > 0 ? '+' : '';

        html += '<tr>';
        html += '<td class="symbol-cell">' + s.symbol + '</td>';
        html += '<td class="price-cell">$' + s.last_price.toFixed(2) + '</td>';
        html += '<td class="price-cell">$' + s.bid_price.toFixed(2) + '</td>';
        html += '<td class="price-cell">$' + s.ask_price.toFixed(2) + '</td>';
        html += '<td class="price-cell ' + changeClass + '">' + changeSign + s.change.toFixed(2) + '</td>';
        html += '<td class="price-cell ' + changeClass + '">' + changeSign + s.change_pct.toFixed(2) + '%</td>';
        html += '<td>' + (s.position_qty > 0 ? s.position_qty + ' shares' : '-') + '</td>';
        html += '<td class="' + (s.position_pnl >= 0 ? 'positive' : 'negative') + '">';
        html += s.position_qty > 0 ? '$' + s.position_pnl.toFixed(2) : '-';
        html += '</td>';
        html += '<td>';
        html += '<input type="number" id="qty-' + s.symbol + '" value="' + defaultQuantity + '" min="1" max="10000"';
        html += ' style="width:65px;padding:4px 6px;background:#0d1117;border:1px solid #30363d;border-radius:4px;color:#c9d1d9;text-align:center;font-size:13px;">';
        html += '</td>';
        html += '<td>';
        html += '<div class="actions-cell">';
        html += '<button class="btn btn-buy" onclick="buyStock(\'' + s.symbol + '\')">Buy</button>';
        html += '<button class="btn btn-sell" onclick="sellStock(\'' + s.symbol + '\')">Sell</button>';
        html += '<button class="btn btn-remove" onclick="removeStock(\'' + s.symbol + '\')">&times;</button>';
        html += '</div>';
        html += '</td>';
        html += '</tr>';
    });

    tbody.innerHTML = html;
}

function renderPositionsTable(positions) {
    const tbody = document.getElementById('positions-table-body');

    if (positions.length === 0) {
        tbody.innerHTML = '<tr><td colspan="7" class="loading">No open positions</td></tr>';
        return;
    }

    let html = '';
    positions.forEach(p => {
        const pnlClass = p.unrealized_pnl >= 0 ? 'positive' : 'negative';
        const rpnlClass = p.realized_pnl >= 0 ? 'positive' : 'negative';

        html += '<tr>';
        html += '<td class="symbol-cell">' + p.symbol + '</td>';
        html += '<td>' + p.quantity + '</td>';
        html += '<td class="price-cell">$' + p.average_cost.toFixed(2) + '</td>';
        html += '<td class="price-cell">$' + p.current_price.toFixed(2) + '</td>';
        html += '<td class="price-cell">$' + p.market_value.toFixed(2) + '</td>';
        html += '<td class="price-cell ' + pnlClass + '">$' + p.unrealized_pnl.toFixed(2) + '</td>';
        html += '<td class="price-cell ' + rpnlClass + '">$' + p.realized_pnl.toFixed(2) + '</td>';
        html += '</tr>';
    });

    tbody.innerHTML = html;
}

function renderOrdersTable(orders) {
    const tbody = document.getElementById('orders-table-body');

    if (orders.length === 0) {
        tbody.innerHTML = '<tr><td colspan="10" class="loading">No orders yet</td></tr>';
        return;
    }

    let html = '';
    orders.forEach(o => {
        const sideClass = o.side === 'BUY' ? 'positive' : 'negative';
        let statusClass = 'neutral';
        if (o.status === 'FILLED') statusClass = 'positive';
        else if (o.status === 'REJECTED' || o.status === 'ERROR') statusClass = 'negative';

        html += '<tr>';
        html += '<td>' + o.id + '</td>';
        html += '<td>' + o.created_at + '</td>';
        html += '<td class="symbol-cell">' + o.symbol + '</td>';
        html += '<td class="' + sideClass + '">' + o.side + '</td>';
        html += '<td>' + o.type + '</td>';
        html += '<td>' + o.quantity + '</td>';
        html += '<td>' + o.filled_quantity + '</td>';
        html += '<td class="price-cell">$' + o.fill_price.toFixed(2) + '</td>';
        html += '<td class="' + statusClass + '">' + o.status + '</td>';
        html += '<td>' + (o.message || '') + '</td>';
        html += '</tr>';
    });

    tbody.innerHTML = html;
}

// ─── Helpers ────────────────────────────────

function formatMoney(value) {
    return '$' + value.toLocaleString('en-US', { minimumFractionDigits: 2, maximumFractionDigits: 2 });
}
)JS";
}