#include "broker/interactive_brokers.h"
#include "core/config.h"

#include <iostream>

// ================================================================
// IMPORTANT: This is a SKELETON implementation.
//
// To connect to real Interactive Brokers TWS/Gateway:
// 1. Download the TWS API from:
//    https://interactivebrokers.github.io/tws-api/
// 2. Add the IB API source files to this project
// 3. Implement the EWrapper callbacks
// 4. Use EClientSocket for sending requests
//
// The structure below shows WHERE each IB API call would go.
// ================================================================

InteractiveBrokersBroker::InteractiveBrokersBroker() {
    auto cfg = Config::instance().get();
    host_ = cfg.ib_host;
    port_ = cfg.ib_port;
    client_id_ = cfg.ib_client_id;
}

InteractiveBrokersBroker::~InteractiveBrokersBroker() {
    disconnect();
}

bool InteractiveBrokersBroker::connect() {
    std::cout << "[IB] Attempting to connect to TWS at "
              << host_ << ":" << port_ << " (clientId=" << client_id_ << ")" << std::endl;

    // TODO: Replace with actual IB API connection:
    //
    // signal_ = EReaderOSSignal(2000);
    // client_ = new EClientSocket(this, &signal_);
    // bool connected = client_->eConnect(host_.c_str(), port_, client_id_);
    // if (connected) {
    //     reader_ = new EReader(client_, &signal_);
    //     reader_->start();
    //     running_ = true;
    //     reader_thread_ = std::thread(&InteractiveBrokersBroker::reader_thread, this);
    // }

    std::cerr << "[IB] ERROR: Real IB connection not implemented." << std::endl;
    std::cerr << "[IB] Please build with -DUSE_SIMULATED_BROKER=ON or implement IB API." << std::endl;

    if (connection_callback_) {
        connection_callback_(false, "IB API not yet implemented - use simulated broker");
    }

    return false;
}

void InteractiveBrokersBroker::disconnect() {
    running_ = false;
    connected_ = false;

    if (reader_thread_.joinable()) {
        reader_thread_.join();
    }

    // TODO:
    // if (reader_) { reader_->stop(); delete reader_; reader_ = nullptr; }
    // if (client_) { client_->eDisconnect(); delete client_; client_ = nullptr; }
}

bool InteractiveBrokersBroker::is_connected() const {
    return connected_;
}

bool InteractiveBrokersBroker::subscribe_market_data(const std::string& symbol) {
    std::lock_guard<std::mutex> lock(mutex_);

    int ticker_id = next_ticker_id_++;
    ticker_id_map_[symbol] = ticker_id;

    // TODO:
    // Contract contract;
    // contract.symbol = symbol;
    // contract.secType = "STK";
    // contract.exchange = "SMART";
    // contract.currency = "USD";
    // client_->reqMktData(ticker_id, contract, "", false, false, TagValueListSPtr());

    std::cout << "[IB] Would subscribe to " << symbol << " (tickerId=" << ticker_id << ")" << std::endl;
    return true;
}

bool InteractiveBrokersBroker::unsubscribe_market_data(const std::string& symbol) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = ticker_id_map_.find(symbol);
    if (it != ticker_id_map_.end()) {
        // TODO: client_->cancelMktData(it->second);
        ticker_id_map_.erase(it);
    }
    return true;
}

double InteractiveBrokersBroker::get_last_price(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = market_data_.find(symbol);
    return it != market_data_.end() ? it->second.last : 0.0;
}

double InteractiveBrokersBroker::get_bid_price(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = market_data_.find(symbol);
    return it != market_data_.end() ? it->second.bid : 0.0;
}

double InteractiveBrokersBroker::get_ask_price(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = market_data_.find(symbol);
    return it != market_data_.end() ? it->second.ask : 0.0;
}

uint64_t InteractiveBrokersBroker::place_order(const Order& order) {
    std::lock_guard<std::mutex> lock(mutex_);

    uint64_t oid = next_order_id_++;

    // TODO:
    // Contract contract;
    // contract.symbol = order.symbol;
    // contract.secType = "STK";
    // contract.exchange = "SMART";
    // contract.currency = "USD";
    //
    // ::Order ibOrder;
    // ibOrder.action = (order.side == OrderSide::BUY) ? "BUY" : "SELL";
    // ibOrder.totalQuantity = order.quantity;
    // ibOrder.orderType = (order.type == OrderType::MARKET) ? "MKT" : "LMT";
    // if (order.type == OrderType::LIMIT) ibOrder.lmtPrice = order.limit_price;
    //
    // client_->placeOrder(oid, contract, ibOrder);

    Order o = order;
    o.id = oid;
    o.status = OrderStatus::REJECTED;
    o.status_message = "IB API not implemented";
    orders_[oid] = o;

    if (order_callback_) order_callback_(o);
    return oid;
}

bool InteractiveBrokersBroker::cancel_order(uint64_t order_id) {
    // TODO: client_->cancelOrder(order_id, "");
    return false;
}

std::vector<Order> InteractiveBrokersBroker::get_open_orders() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Order> result;
    for (auto& [id, order] : orders_) {
        if (order.status == OrderStatus::SUBMITTED ||
            order.status == OrderStatus::PARTIALLY_FILLED) {
            result.push_back(order);
        }
    }
    return result;
}

std::vector<Order> InteractiveBrokersBroker::get_order_history() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Order> result;
    for (auto& [id, order] : orders_) {
        result.push_back(order);
    }
    return result;
}

std::map<std::string, Position> InteractiveBrokersBroker::get_positions() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return positions_;
}

double InteractiveBrokersBroker::get_account_cash() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cash_;
}

double InteractiveBrokersBroker::get_account_value() const {
    std::lock_guard<std::mutex> lock(mutex_);
    double total = cash_;
    for (auto& [sym, pos] : positions_) {
        total += pos.quantity * pos.current_price;
    }
    return total;
}

void InteractiveBrokersBroker::set_price_callback(PriceCallback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    price_callback_ = cb;
}

void InteractiveBrokersBroker::set_order_callback(OrderCallback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    order_callback_ = cb;
}

void InteractiveBrokersBroker::set_connection_callback(ConnectionCallback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    connection_callback_ = cb;
}

void InteractiveBrokersBroker::process_messages() {
    // TODO: In real implementation, the EReader thread handles this via signal_.waitForSignal()
}

void InteractiveBrokersBroker::reader_thread() {
    // TODO:
    // while (running_) {
    //     signal_.waitForSignal();
    //     reader_->processMsgs();
    // }
}