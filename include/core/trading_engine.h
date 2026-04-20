#pragma once

#include "broker/broker_interface.h"
#include "core/stock_scanner.h"
#include "core/order.h"
#include "core/position.h"

#include <memory>
#include <vector>
#include <mutex>
#include <functional>

class TradingEngine {
public:
    TradingEngine();
    ~TradingEngine();

    bool initialize(const std::string& broker_type);
    void shutdown();

    // Scanner
    StockScanner* get_scanner() { return scanner_.get(); }

    // Broker
    BrokerInterface* get_broker() { return broker_.get(); }

    // Trading
    uint64_t buy_market(const std::string& symbol, int quantity);
    uint64_t sell_market(const std::string& symbol, int quantity);
    uint64_t buy_limit(const std::string& symbol, int quantity, double price);
    uint64_t sell_limit(const std::string& symbol, int quantity, double price);
    bool cancel_order(uint64_t order_id);

    // Orders & Positions
    std::vector<Order> get_order_history() const;
    std::vector<Order> get_open_orders() const;
    std::map<std::string, Position> get_positions() const;

    // Account
    double get_account_cash() const;
    double get_account_value() const;

    bool is_connected() const;

private:
    void on_order_update(const Order& order);

    std::unique_ptr<BrokerInterface> broker_;
    std::unique_ptr<StockScanner> scanner_;
    mutable std::mutex mutex_;

    std::vector<Order> order_log_;
};