#pragma once

#include <string>

struct Position {
    std::string symbol;
    int quantity = 0;
    double average_cost = 0.0;
    double current_price = 0.0;
    double unrealized_pnl = 0.0;
    double realized_pnl = 0.0;

    double market_value() const {
        return quantity * current_price;
    }

    void update_pnl() {
        if (quantity != 0) {
            unrealized_pnl = (current_price - average_cost) * quantity;
        } else {
            unrealized_pnl = 0.0;
        }
    }
};