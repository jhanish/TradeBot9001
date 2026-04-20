#include "core/config.h"
#include "core/trading_engine.h"
#include "web/web_server.h"
#include "service/service_manager.h"

#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include <atomic>
#include <csignal>

#ifdef PLATFORM_WINDOWS
#include <direct.h>
#define MKDIR(dir) _mkdir(dir)
#else
#include <sys/stat.h>
#define MKDIR(dir) mkdir(dir, 0755)
#endif

static std::atomic<bool> g_running{true};
static TradingEngine* g_engine = nullptr;
static WebServer* g_web_server = nullptr;

void print_usage(const char* program) {
    std::cout << "\nTrading Service v1.0\n" << std::endl;
    std::cout << "Usage: " << program << " [options]\n" << std::endl;
    std::cout << "Options:" << std::endl;
    std::cout << "  (no args)         Run in foreground/console mode" << std::endl;
    std::cout << "  --service         Run as system service/daemon" << std::endl;
    std::cout << "  --install         Install as system service" << std::endl;
    std::cout << "  --uninstall       Uninstall system service" << std::endl;
    std::cout << "  --port <port>     Set web UI port (default: 8080)" << std::endl;
    std::cout << "  --config <path>   Config file path (default: data/config.json)" << std::endl;
    std::cout << "  --help            Show this help" << std::endl;
    std::cout << std::endl;
}

void service_main_func() {
    auto cfg = Config::instance().get();

    // Create trading engine
    TradingEngine engine;
    g_engine = &engine;

    std::string broker_type = cfg.broker_type;
#ifdef USE_SIMULATED_BROKER
    broker_type = "simulated";
#endif

    if (!engine.initialize(broker_type)) {
        std::cerr << "[Main] Failed to initialize trading engine" << std::endl;
        return;
    }

    // Create and start web server
    WebServer web_server(&engine);
    g_web_server = &web_server;

    if (!web_server.start(cfg.web_host, cfg.web_port)) {
        std::cerr << "[Main] Failed to start web server" << std::endl;
        engine.shutdown();
        return;
    }

    std::cout << "\n========================================" << std::endl;
    std::cout << "  Trading Service is running!" << std::endl;
    std::cout << "  Web UI: http://localhost:" << cfg.web_port << std::endl;
    std::cout << "  Broker: " << broker_type << std::endl;
    std::cout << "  Scan interval: " << cfg.scan_interval_seconds << "s" << std::endl;
    std::cout << "========================================\n" << std::endl;

    // Main loop
    while (g_running && !ServiceManager::instance().should_stop()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    std::cout << "[Main] Shutting down..." << std::endl;
    web_server.stop();
    engine.shutdown();
    g_engine = nullptr;
    g_web_server = nullptr;
    std::cout << "[Main] Goodbye!" << std::endl;
}

void service_stop_func() {
    g_running = false;
}

int main(int argc, char* argv[]) {
    std::string config_path = "data/config.json";
    bool run_as_service = false;
    bool install_service = false;
    bool uninstall_service = false;
    int override_port = 0;

    // Parse command line
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return 0;
        }
        else if (arg == "--service") {
            run_as_service = true;
        }
        else if (arg == "--install") {
            install_service = true;
        }
        else if (arg == "--uninstall") {
            uninstall_service = true;
        }
        else if (arg == "--port" && i + 1 < argc) {
            override_port = std::stoi(argv[++i]);
        }
        else if (arg == "--config" && i + 1 < argc) {
            config_path = argv[++i];
        }
        else {
            std::cerr << "Unknown option: " << arg << std::endl;
            print_usage(argv[0]);
            return 1;
        }
    }

    // Handle install/uninstall
    if (install_service) {
        return ServiceManager::instance().install_service(
            "TradingService", "Trading Service with Web Interface") ? 0 : 1;
    }
    if (uninstall_service) {
        return ServiceManager::instance().uninstall_service("TradingService") ? 0 : 1;
    }

    // Ensure data directory exists
    MKDIR("data");

    // Load configuration
    Config::instance().load(config_path);

    // Apply overrides
    if (override_port > 0) {
        auto cfg = Config::instance().get();
        cfg.web_port = override_port;
        Config::instance().set(cfg);
    }

    // Save default config if it didn't exist
    Config::instance().save(config_path);

    // Run
    if (run_as_service) {
        return ServiceManager::instance().run_as_service(service_main_func, service_stop_func);
    }
    else {
        return ServiceManager::instance().run_foreground(service_main_func, service_stop_func);
    }
}