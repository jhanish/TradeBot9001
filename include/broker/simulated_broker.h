#pragma once

#include "broker/broker_interface.h"

#include <map>
#include <vector>
#include <mutex>
#include <atomic>
#include <random>
#include <thread>

class SimulatedBroker : public BrokerInterface {
public:
    SimulatedBroker();
    ~SimulatedBroker() override;

    bool connect() override;
    void disconnect() override;
    bool is_connected() const override;

    bool subscribe_market_data(const std::string& symbol) override;
    bool unsubscribe_market_data(const std::string& symbol) override;
    double get_last_price(const std::string& symbol) const override;
    double get_bid_price(const std::string& symbol) const override;
    double get_ask_price(const std::string& symbol) const override;

    uint64_t place_order(const Order& order) override;
    bool cancel_order(uint64_t order_id) override;
    std::vector<Order> get_open_orders() const override;
    std::vector<Order> get_order_history() const override;

    std::map<std::string, Position> get_positions() const override;
    double get_account_cash() const override;
    double get_account_value() const override;

    void set_price_callback(PriceCallback cb) override;
    void set_order_callback(OrderCallback cb) override;
    void set_connection_callback(ConnectionCallback cb) override;

    void process_messages() override;

private:
    void price_simulation_thread();
    void initialize_prices();

    struct MarketData {
        double last = 0.0;
        double bid = 0.0;
        double ask = 0.0;
        int64_t volume = 0;
        double base_price = 0.0;
    };

    mutable std::mutex mutex_;
    std::atomic<bool> connected_{false};
    std::atomic<bool> running_{false};
    std::atomic<uint64_t> next_order_id_{1};

    std::map<std::string, MarketData> market_data_;
    std::map<uint64_t, Order> orders_;
    std::map<std::string, Position> positions_;
    double cash_ = 100000.0;

    PriceCallback price_callback_;
    OrderCallback order_callback_;
    ConnectionCallback connection_callback_;

    std::thread sim_thread_;
    std::mt19937 rng_;
};