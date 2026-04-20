#pragma once

#include <string>
#include <chrono>
#include <cstdint>

enum class OrderSide {
    BUY,
    SELL
};

enum class OrderType {
    MARKET,
    LIMIT,
    STOP
};

enum class OrderStatus {
    PENDING,
    SUBMITTED,
    FILLED,
    PARTIALLY_FILLED,
    CANCELLED,
    REJECTED,
    ERROR
};

struct Order {
    uint64_t id = 0;
    std::string symbol;
    OrderSide side = OrderSide::BUY;
    OrderType type = OrderType::MARKET;
    int quantity = 0;
    double limit_price = 0.0;
    double stop_price = 0.0;
    double fill_price = 0.0;
    int filled_quantity = 0;
    OrderStatus status = OrderStatus::PENDING;
    std::string status_message;
    std::chrono::system_clock::time_point created_at;
    std::chrono::system_clock::time_point updated_at;

    Order() : created_at(std::chrono::system_clock::now()),
              updated_at(std::chrono::system_clock::now()) {}

    std::string side_str() const {
        return side == OrderSide::BUY ? "BUY" : "SELL";
    }

    std::string type_str() const {
        switch (type) {
            case OrderType::MARKET: return "MARKET";
            case OrderType::LIMIT:  return "LIMIT";
            case OrderType::STOP:   return "STOP";
            default: return "UNKNOWN";
        }
    }

    std::string status_str() const {
        switch (status) {
            case OrderStatus::PENDING:          return "PENDING";
            case OrderStatus::SUBMITTED:        return "SUBMITTED";
            case OrderStatus::FILLED:           return "FILLED";
            case OrderStatus::PARTIALLY_FILLED: return "PARTIALLY_FILLED";
            case OrderStatus::CANCELLED:        return "CANCELLED";
            case OrderStatus::REJECTED:         return "REJECTED";
            case OrderStatus::ERROR:            return "ERROR";
            default: return "UNKNOWN";
        }
    }
};