#include "broker/simulated_broker.h"
#include "core/config.h"

#include <iostream>
#include <cmath>
#include <algorithm>

SimulatedBroker::SimulatedBroker()
    : rng_(std::random_device{}())
{
    auto cfg = Config::instance().get();
    cash_ = cfg.account_cash;
    initialize_prices();
}

SimulatedBroker::~SimulatedBroker() {
    disconnect();
}

void SimulatedBroker::initialize_prices() {
    // Starting prices for well-known stocks
    std::map<std::string, double> known_prices = {
        {"NVDA", 875.0}, {"MSFT", 420.0}, {"GOOGL", 155.0},
        {"AAPL", 185.0}, {"AMZN", 180.0}, {"META", 500.0},
        {"TSLA", 175.0}, {"AMD", 165.0},  {"INTC", 43.0},
        {"NFLX", 620.0}, {"SPY", 510.0},  {"QQQ", 440.0},
        {"BABA", 75.0},  {"DIS", 115.0},  {"PYPL", 65.0},
        {"CRM", 295.0},  {"UBER", 78.0},  {"COIN", 225.0}
    };

    for (auto& [sym, price] : known_prices) {
        MarketData md;
        md.base_price = price;
        md.last = price;
        md.bid = price - 0.01;
        md.ask = price + 0.01;
        md.volume = 1000000;
        market_data_[sym] = md;
    }
}

bool SimulatedBroker::connect() {
    connected_ = true;
    running_ = true;

    sim_thread_ = std::thread(&SimulatedBroker::price_simulation_thread, this);

    if (connection_callback_) {
        connection_callback_(true, "Connected to simulated broker");
    }

    std::cout << "[SimBroker] Connected (simulated mode)" << std::endl;
    return true;
}

void SimulatedBroker::disconnect() {
    running_ = false;
    connected_ = false;

    if (sim_thread_.joinable()) {
        sim_thread_.join();
    }

    if (connection_callback_) {
        connection_callback_(false, "Disconnected from simulated broker");
    }

    std::cout << "[SimBroker] Disconnected" << std::endl;
}

bool SimulatedBroker::is_connected() const {
    return connected_;
}

bool SimulatedBroker::subscribe_market_data(const std::string& symbol) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (market_data_.find(symbol) == market_data_.end()) {
        // Generate a random starting price for unknown stocks
        std::uniform_real_distribution<double> dist(20.0, 500.0);
        double price = std::round(dist(rng_) * 100.0) / 100.0;

        MarketData md;
        md.base_price = price;
        md.last = price;
        md.bid = price - 0.01;
        md.ask = price + 0.01;
        md.volume = 500000;
        market_data_[symbol] = md;
    }

    std::cout << "[SimBroker] Subscribed to market data for " << symbol << std::endl;
    return true;
}

bool SimulatedBroker::unsubscribe_market_data(const std::string& symbol) {
    std::cout << "[SimBroker] Unsubscribed from market data for " << symbol << std::endl;
    return true;
}

double SimulatedBroker::get_last_price(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = market_data_.find(symbol);
    return it != market_data_.end() ? it->second.last : 0.0;
}

double SimulatedBroker::get_bid_price(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = market_data_.find(symbol);
    return it != market_data_.end() ? it->second.bid : 0.0;
}

double SimulatedBroker::get_ask_price(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = market_data_.find(symbol);
    return it != market_data_.end() ? it->second.ask : 0.0;
}

uint64_t SimulatedBroker::place_order(const Order& order) {
    std::lock_guard<std::mutex> lock(mutex_);

    Order o = order;
    o.id = next_order_id_++;
    o.created_at = std::chrono::system_clock::now();

    // Simulate immediate fill for market orders
    if (o.type == OrderType::MARKET) {
        auto it = market_data_.find(o.symbol);
        if (it == market_data_.end()) {
            o.status = OrderStatus::REJECTED;
            o.status_message = "No market data available for " + o.symbol;
            orders_[o.id] = o;
            if (order_callback_) order_callback_(o);
            return o.id;
        }

        double fill_price = (o.side == OrderSide::BUY) ? it->second.ask : it->second.bid;
        double total_cost = fill_price * o.quantity;

        if (o.side == OrderSide::BUY) {
            if (total_cost > cash_) {
                o.status = OrderStatus::REJECTED;
                o.status_message = "Insufficient funds";
                orders_[o.id] = o;
                if (order_callback_) order_callback_(o);
                return o.id;
            }

            cash_ -= total_cost;

            auto& pos = positions_[o.symbol];
            pos.symbol = o.symbol;
            double old_cost = pos.average_cost * pos.quantity;
            pos.quantity += o.quantity;
            pos.average_cost = (pos.quantity > 0) ?
                (old_cost + total_cost) / pos.quantity : 0.0;
            pos.current_price = fill_price;
            pos.update_pnl();
        }
        else { // SELL
            auto pos_it = positions_.find(o.symbol);
            if (pos_it == positions_.end() || pos_it->second.quantity < o.quantity) {
                o.status = OrderStatus::REJECTED;
                o.status_message = "Insufficient shares to sell";
                orders_[o.id] = o;
                if (order_callback_) order_callback_(o);
                return o.id;
            }

            cash_ += total_cost;

            auto& pos = pos_it->second;
            double realized = (fill_price - pos.average_cost) * o.quantity;
            pos.realized_pnl += realized;
            pos.quantity -= o.quantity;
            pos.current_price = fill_price;

            if (pos.quantity == 0) {
                pos.average_cost = 0.0;
                pos.unrealized_pnl = 0.0;
            } else {
                pos.update_pnl();
            }
        }

        o.fill_price = fill_price;
        o.filled_quantity = o.quantity;
        o.status = OrderStatus::FILLED;
        o.status_message = "Filled at " + std::to_string(fill_price);
        o.updated_at = std::chrono::system_clock::now();
    }
    else {
        o.status = OrderStatus::SUBMITTED;
        o.status_message = "Order submitted";
    }

    orders_[o.id] = o;

    std::cout << "[SimBroker] Order " << o.id << ": " << o.side_str() << " "
              << o.quantity << " " << o.symbol << " @ " << o.fill_price
              << " [" << o.status_str() << "]" << std::endl;

    if (order_callback_) {
        order_callback_(o);
    }

    return o.id;
}

bool SimulatedBroker::cancel_order(uint64_t order_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = orders_.find(order_id);
    if (it == orders_.end()) return false;

    if (it->second.status == OrderStatus::SUBMITTED ||
        it->second.status == OrderStatus::PENDING) {
        it->second.status = OrderStatus::CANCELLED;
        it->second.status_message = "Cancelled by user";
        it->second.updated_at = std::chrono::system_clock::now();
        if (order_callback_) order_callback_(it->second);
        return true;
    }
    return false;
}

std::vector<Order> SimulatedBroker::get_open_orders() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Order> result;
    for (auto& [id, order] : orders_) {
        if (order.status == OrderStatus::SUBMITTED ||
            order.status == OrderStatus::PENDING ||
            order.status == OrderStatus::PARTIALLY_FILLED) {
            result.push_back(order);
        }
    }
    return result;
}

std::vector<Order> SimulatedBroker::get_order_history() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Order> result;
    result.reserve(orders_.size());
    for (auto& [id, order] : orders_) {
        result.push_back(order);
    }
    // Sort by creation time, newest first
    std::sort(result.begin(), result.end(), [](const Order& a, const Order& b) {
        return a.created_at > b.created_at;
    });
    return result;
}

std::map<std::string, Position> SimulatedBroker::get_positions() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return positions_;
}

double SimulatedBroker::get_account_cash() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cash_;
}

double SimulatedBroker::get_account_value() const {
    std::lock_guard<std::mutex> lock(mutex_);
    double total = cash_;
    for (auto& [sym, pos] : positions_) {
        total += pos.quantity * pos.current_price;
    }
    return total;
}

void SimulatedBroker::set_price_callback(PriceCallback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    price_callback_ = cb;
}

void SimulatedBroker::set_order_callback(OrderCallback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    order_callback_ = cb;
}

void SimulatedBroker::set_connection_callback(ConnectionCallback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    connection_callback_ = cb;
}

void SimulatedBroker::process_messages() {
    // Update position prices
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [sym, pos] : positions_) {
        auto md_it = market_data_.find(sym);
        if (md_it != market_data_.end()) {
            pos.current_price = md_it->second.last;
            pos.update_pnl();
        }
    }
}

void SimulatedBroker::price_simulation_thread() {
    std::cout << "[SimBroker] Price simulation thread started" << std::endl;

    while (running_) {
        {
            std::lock_guard<std::mutex> lock(mutex_);

            std::normal_distribution<double> dist(0.0, 0.001); // 0.1% std dev

            for (auto& [symbol, md] : market_data_) {
                double change = dist(rng_);
                md.last *= (1.0 + change);
                md.last = std::round(md.last * 100.0) / 100.0;
                md.bid = md.last - 0.01;
                md.ask = md.last + 0.01;

                std::uniform_int_distribution<int64_t> vol_dist(1000, 50000);
                md.volume += vol_dist(rng_);

                if (price_callback_) {
                    price_callback_(symbol, md.last, md.bid, md.ask, md.volume);
                }
            }
        }

        // Sleep for ~1 second between price updates
        for (int i = 0; i < 10 && running_; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    std::cout << "[SimBroker] Price simulation thread stopped" << std::endl;
}

// Factory function
std::unique_ptr<BrokerInterface> create_broker(const std::string& type) {
#ifdef USE_SIMULATED_BROKER
    (void)type;
    std::cout << "[Broker] Creating simulated broker (USE_SIMULATED_BROKER defined)" << std::endl;
    return std::make_unique<SimulatedBroker>();
#else
    if (type == "interactive_brokers" || type == "ib") {
        std::cout << "[Broker] Creating Interactive Brokers connection" << std::endl;
        return std::make_unique<InteractiveBrokersBroker>();
    }
    std::cout << "[Broker] Creating simulated broker (fallback)" << std::endl;
    return std::make_unique<SimulatedBroker>();
#endif
}