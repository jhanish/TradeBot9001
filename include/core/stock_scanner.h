#pragma once

#include "broker/broker_interface.h"

#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <thread>
#include <atomic>
#include <functional>

struct StockData {
    std::string symbol;
    double last_price = 0.0;
    double bid_price = 0.0;
    double ask_price = 0.0;
    double change = 0.0;
    double change_pct = 0.0;
    double prev_close = 0.0;
    int64_t volume = 0;
    bool subscribed = false;
};

class StockScanner {
public:
    StockScanner(BrokerInterface* broker);
    ~StockScanner();

    void start(int interval_seconds = 15);
    void stop();

    void add_symbol(const std::string& symbol);
    void remove_symbol(const std::string& symbol);
    std::vector<std::string> get_symbols() const;

    StockData get_stock_data(const std::string& symbol) const;
    std::vector<StockData> get_all_stock_data() const;

    void set_scan_interval(int seconds);
    int get_scan_interval() const;

private:
    void scan_thread();
    void on_price_update(const std::string& symbol, double price, double bid, double ask, int64_t volume);

    BrokerInterface* broker_;
    mutable std::mutex mutex_;
    std::atomic<bool> running_{false};
    std::atomic<int> interval_seconds_{15};
    std::thread thread_;

    std::map<std::string, StockData> stocks_;
};