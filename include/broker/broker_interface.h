#pragma once

#include "core/order.h"
#include "core/position.h"

#include <string>
#include <vector>
#include <functional>
#include <map>
#include <memory>

// Callback types
using PriceCallback = std::function<void(const std::string& symbol, double price, double bid, double ask, int64_t volume)>;
using OrderCallback = std::function<void(const Order& order)>;
using ConnectionCallback = std::function<void(bool connected, const std::string& message)>;

class BrokerInterface {
public:
    virtual ~BrokerInterface() = default;

    // Connection
    virtual bool connect() = 0;
    virtual void disconnect() = 0;
    virtual bool is_connected() const = 0;

    // Market data
    virtual bool subscribe_market_data(const std::string& symbol) = 0;
    virtual bool unsubscribe_market_data(const std::string& symbol) = 0;
    virtual double get_last_price(const std::string& symbol) const = 0;
    virtual double get_bid_price(const std::string& symbol) const = 0;
    virtual double get_ask_price(const std::string& symbol) const = 0;

    // Orders
    virtual uint64_t place_order(const Order& order) = 0;
    virtual bool cancel_order(uint64_t order_id) = 0;
    virtual std::vector<Order> get_open_orders() const = 0;
    virtual std::vector<Order> get_order_history() const = 0;

    // Positions
    virtual std::map<std::string, Position> get_positions() const = 0;

    // Account
    virtual double get_account_cash() const = 0;
    virtual double get_account_value() const = 0;

    // Callbacks
    virtual void set_price_callback(PriceCallback cb) = 0;
    virtual void set_order_callback(OrderCallback cb) = 0;
    virtual void set_connection_callback(ConnectionCallback cb) = 0;

    // Processing (call periodically for brokers that need message pumping)
    virtual void process_messages() = 0;
};

// Factory
std::unique_ptr<BrokerInterface> create_broker(const std::string& type);