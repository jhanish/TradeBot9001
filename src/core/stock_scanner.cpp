#include "core/stock_scanner.h"

#include <iostream>
#include <algorithm>

StockScanner::StockScanner(BrokerInterface* broker)
    : broker_(broker)
{
}

StockScanner::~StockScanner() {
    stop();
}

void StockScanner::start(int interval_seconds) {
    if (running_) return;

    interval_seconds_ = interval_seconds;
    running_ = true;

    // Set up price callback
    broker_->set_price_callback(
        [this](const std::string& symbol, double price, double bid, double ask, int64_t volume) {
            on_price_update(symbol, price, bid, ask, volume);
        }
    );

    thread_ = std::thread(&StockScanner::scan_thread, this);
    std::cout << "[Scanner] Started with " << interval_seconds << "s interval" << std::endl;
}

void StockScanner::stop() {
    running_ = false;
    if (thread_.joinable()) {
        thread_.join();
    }
    std::cout << "[Scanner] Stopped" << std::endl;
}

void StockScanner::add_symbol(const std::string& symbol) {
    std::string sym = symbol;
    // Uppercase
    std::transform(sym.begin(), sym.end(), sym.begin(), ::toupper);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stocks_.find(sym) != stocks_.end()) {
            return; // Already exists
        }

        StockData sd;
        sd.symbol = sym;
        sd.subscribed = false;
        stocks_[sym] = sd;
    }

    broker_->subscribe_market_data(sym);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        stocks_[sym].subscribed = true;
    }

    std::cout << "[Scanner] Added " << sym << std::endl;
}

void StockScanner::remove_symbol(const std::string& symbol) {
    std::string sym = symbol;
    std::transform(sym.begin(), sym.end(), sym.begin(), ::toupper);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = stocks_.find(sym);
        if (it == stocks_.end()) return;
        stocks_.erase(it);
    }

    broker_->unsubscribe_market_data(sym);
    std::cout << "[Scanner] Removed " << sym << std::endl;
}

std::vector<std::string> StockScanner::get_symbols() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> result;
    result.reserve(stocks_.size());
    for (auto& [sym, data] : stocks_) {
        result.push_back(sym);
    }
    return result;
}

StockData StockScanner::get_stock_data(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = stocks_.find(symbol);
    if (it != stocks_.end()) {
        return it->second;
    }
    return StockData{};
}

std::vector<StockData> StockScanner::get_all_stock_data() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<StockData> result;
    result.reserve(stocks_.size());
    for (auto& [sym, data] : stocks_) {
        result.push_back(data);
    }
    // Sort alphabetically
    std::sort(result.begin(), result.end(),
        [](const StockData& a, const StockData& b) { return a.symbol < b.symbol; });
    return result;
}

void StockScanner::set_scan_interval(int seconds) {
    interval_seconds_ = std::max(1, seconds);
}

int StockScanner::get_scan_interval() const {
    return interval_seconds_;
}

void StockScanner::scan_thread() {
    while (running_) {
        // Process broker messages (important for simulated broker price updates)
        broker_->process_messages();

        // Update prices from broker
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (auto& [sym, data] : stocks_) {
                double new_price = broker_->get_last_price(sym);
                if (new_price > 0) {
                    if (data.prev_close == 0.0 && data.last_price == 0.0) {
                        data.prev_close = new_price;
                    }
                    if (data.last_price > 0 && data.prev_close == 0) {
                        data.prev_close = data.last_price;
                    }

                    data.last_price = new_price;
                    data.bid_price = broker_->get_bid_price(sym);
                    data.ask_price = broker_->get_ask_price(sym);

                    if (data.prev_close > 0) {
                        data.change = data.last_price - data.prev_close;
                        data.change_pct = (data.change / data.prev_close) * 100.0;
                    }
                }
            }
        }

        // Sleep in small increments so we can stop quickly
        int total_ms = interval_seconds_ * 1000;
        int slept = 0;
        while (slept < total_ms && running_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            slept += 100;
        }
    }
}

void StockScanner::on_price_update(const std::string& symbol, double price,
                                     double bid, double ask, int64_t volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = stocks_.find(symbol);
    if (it != stocks_.end()) {
        auto& data = it->second;
        if (data.prev_close == 0.0) {
            data.prev_close = price;
        }
        data.last_price = price;
        data.bid_price = bid;
        data.ask_price = ask;
        data.volume = volume;

        if (data.prev_close > 0) {
            data.change = data.last_price - data.prev_close;
            data.change_pct = (data.change / data.prev_close) * 100.0;
        }
    }
}