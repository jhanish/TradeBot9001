#pragma once

#include <string>
#include <vector>
#include <mutex>

struct AppConfig {
    // Web server
    std::string web_host = "0.0.0.0";
    int web_port = 8080;

    // Scanner
    int scan_interval_seconds = 15;

    // Broker
    std::string broker_type = "simulated"; // "interactive_brokers" or "simulated"
    std::string ib_host = "127.0.0.1";
    int ib_port = 7497; // 7497 for paper, 7496 for live
    int ib_client_id = 1;

    // Default watchlist
    std::vector<std::string> watchlist = {"NVDA", "MSFT", "GOOGL"};

    // Default order quantity
    int default_quantity = 1;

    // Account
    double account_cash = 100000.0; // For simulated broker
};

class Config {
public:
    static Config& instance();

    bool load(const std::string& filepath);
    bool save(const std::string& filepath);

    AppConfig get() const;
    void set(const AppConfig& cfg);

    // Watchlist management
    std::vector<std::string> get_watchlist() const;
    void add_to_watchlist(const std::string& symbol);
    void remove_from_watchlist(const std::string& symbol);

private:
    Config() = default;
    Config(const Config&) = delete;
    Config& operator=(const Config&) = delete;

    mutable std::mutex mutex_;
    AppConfig config_;
    std::string config_path_;
};