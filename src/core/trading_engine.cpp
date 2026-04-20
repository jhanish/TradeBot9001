#include "core/trading_engine.h"
#include "core/config.h"

#include <iostream>

TradingEngine::TradingEngine() = default;

TradingEngine::~TradingEngine() {
    shutdown();
}

bool TradingEngine::initialize(const std::string& broker_type) {
    std::cout << "[Engine] Initializing with broker type: " << broker_type << std::endl;

    // Create broker
    broker_ = create_broker(broker_type);
    if (!broker_) {
        std::cerr << "[Engine] Failed to create broker" << std::endl;
        return false;
    }

    // Set order callback
    broker_->set_order_callback([this](const Order& order) {
        on_order_update(order);
    });

    // Connect to broker
    if (!broker_->connect()) {
        std::cerr << "[Engine] Failed to connect to broker" << std::endl;
        return false;
    }

    // Create scanner
    scanner_ = std::make_unique<StockScanner>(broker_.get());

    // Add default watchlist
    auto cfg = Config::instance().get();
    for (auto& symbol : cfg.watchlist) {
        scanner_->add_symbol(symbol);
    }

    // Start scanner
    scanner_->start(cfg.scan_interval_seconds);

    std::cout << "[Engine] Initialized successfully" << std::endl;
    return true;
}

void TradingEngine::shutdown() {
    std::cout << "[Engine] Shutting down..." << std::endl;

    if (scanner_) {
        scanner_->stop();
        scanner_.reset();
    }

    if (broker_) {
        broker_->disconnect();
        broker_.reset();
    }

    // Save config
    Config::instance().save("");

    std::cout << "[Engine] Shutdown complete" << std::endl;
}

uint64_t TradingEngine::buy_market(const std::string& symbol, int quantity) {
    if (!broker_ || !broker_->is_connected()) {
        std::cerr << "[Engine] Not connected to broker" << std::endl;
        return 0;
    }

    Order order;
    order.symbol = symbol;
    order.side = OrderSide::BUY;
    order.type = OrderType::MARKET;
    order.quantity = quantity;

    std::cout << "[Engine] Placing BUY MARKET order: " << quantity << " " << symbol << std::endl;
    return broker_->place_order(order);
}

uint64_t TradingEngine::sell_market(const std::string& symbol, int quantity) {
    if (!broker_ || !broker_->is_connected()) {
        std::cerr << "[Engine] Not connected to broker" << std::endl;
        return 0;
    }

    Order order;
    order.symbol = symbol;
    order.side = OrderSide::SELL;
    order.type = OrderType::MARKET;
    order.quantity = quantity;

    std::cout << "[Engine] Placing SELL MARKET order: " << quantity << " " << symbol << std::endl;
    return broker_->place_order(order);
}

uint64_t TradingEngine::buy_limit(const std::string& symbol, int quantity, double price) {
    if (!broker_ || !broker_->is_connected()) return 0;

    Order order;
    order.symbol = symbol;
    order.side = OrderSide::BUY;
    order.type = OrderType::LIMIT;
    order.quantity = quantity;
    order.limit_price = price;

    return broker_->place_order(order);
}

uint64_t TradingEngine::sell_limit(const std::string& symbol, int quantity, double price) {
    if (!broker_ || !broker_->is_connected()) return 0;

    Order order;
    order.symbol = symbol;
    order.side = OrderSide::SELL;
    order.type = OrderType::LIMIT;
    order.quantity = quantity;
    order.limit_price = price;

    return broker_->place_order(order);
}

bool TradingEngine::cancel_order(uint64_t order_id) {
    if (!broker_) return false;
    return broker_->cancel_order(order_id);
}

std::vector<Order> TradingEngine::get_order_history() const {
    if (!broker_) return {};
    return broker_->get_order_history();
}

std::vector<Order> TradingEngine::get_open_orders() const {
    if (!broker_) return {};
    return broker_->get_open_orders();
}

std::map<std::string, Position> TradingEngine::get_positions() const {
    if (!broker_) return {};
    return broker_->get_positions();
}

double TradingEngine::get_account_cash() const {
    if (!broker_) return 0.0;
    return broker_->get_account_cash();
}

double TradingEngine::get_account_value() const {
    if (!broker_) return 0.0;
    return broker_->get_account_value();
}

bool TradingEngine::is_connected() const {
    return broker_ && broker_->is_connected();
}

void TradingEngine::on_order_update(const Order& order) {
    std::lock_guard<std::mutex> lock(mutex_);
    order_log_.push_back(order);
}