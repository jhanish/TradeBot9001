#include "core/config.h"

#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <algorithm>

using json = nlohmann::json;

Config& Config::instance() {
    static Config inst;
    return inst;
}

bool Config::load(const std::string& filepath) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_path_ = filepath;

    try {
        std::ifstream file(filepath);
        if (!file.is_open()) {
            std::cout << "[Config] No config file found at " << filepath
                      << ", using defaults." << std::endl;
            return false;
        }

        json j;
        file >> j;

        if (j.contains("web_host"))    config_.web_host = j["web_host"].get<std::string>();
        if (j.contains("web_port"))    config_.web_port = j["web_port"].get<int>();
        if (j.contains("scan_interval_seconds"))
            config_.scan_interval_seconds = j["scan_interval_seconds"].get<int>();
        if (j.contains("broker_type")) config_.broker_type = j["broker_type"].get<std::string>();
        if (j.contains("ib_host"))     config_.ib_host = j["ib_host"].get<std::string>();
        if (j.contains("ib_port"))     config_.ib_port = j["ib_port"].get<int>();
        if (j.contains("ib_client_id"))config_.ib_client_id = j["ib_client_id"].get<int>();
        if (j.contains("default_quantity"))
            config_.default_quantity = j["default_quantity"].get<int>();
        if (j.contains("account_cash"))
            config_.account_cash = j["account_cash"].get<double>();

        if (j.contains("watchlist")) {
            config_.watchlist.clear();
            for (auto& sym : j["watchlist"]) {
                config_.watchlist.push_back(sym.get<std::string>());
            }
        }

        std::cout << "[Config] Loaded configuration from " << filepath << std::endl;
        return true;
    }
    catch (const std::exception& e) {
        std::cerr << "[Config] Error loading config: " << e.what() << std::endl;
        return false;
    }
}

bool Config::save(const std::string& filepath) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::string path = filepath.empty() ? config_path_ : filepath;
    if (path.empty()) path = "data/config.json";

    try {
        json j;
        j["web_host"] = config_.web_host;
        j["web_port"] = config_.web_port;
        j["scan_interval_seconds"] = config_.scan_interval_seconds;
        j["broker_type"] = config_.broker_type;
        j["ib_host"] = config_.ib_host;
        j["ib_port"] = config_.ib_port;
        j["ib_client_id"] = config_.ib_client_id;
        j["default_quantity"] = config_.default_quantity;
        j["account_cash"] = config_.account_cash;
        j["watchlist"] = config_.watchlist;

        std::ofstream file(path);
        if (!file.is_open()) {
            std::cerr << "[Config] Cannot open file for writing: " << path << std::endl;
            return false;
        }

        file << j.dump(4);
        std::cout << "[Config] Saved configuration to " << path << std::endl;
        return true;
    }
    catch (const std::exception& e) {
        std::cerr << "[Config] Error saving config: " << e.what() << std::endl;
        return false;
    }
}

AppConfig Config::get() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return config_;
}

void Config::set(const AppConfig& cfg) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_ = cfg;
}

std::vector<std::string> Config::get_watchlist() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return config_.watchlist;
}

void Config::add_to_watchlist(const std::string& symbol) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find(config_.watchlist.begin(), config_.watchlist.end(), symbol);
    if (it == config_.watchlist.end()) {
        config_.watchlist.push_back(symbol);
    }
}

void Config::remove_from_watchlist(const std::string& symbol) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_.watchlist.erase(
        std::remove(config_.watchlist.begin(), config_.watchlist.end(), symbol),
        config_.watchlist.end()
    );
}