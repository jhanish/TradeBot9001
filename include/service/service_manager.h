#pragma once

#include <string>
#include <functional>
#include <atomic>

class ServiceManager {
public:
    static ServiceManager& instance();

    // Run as a service/daemon
    bool install_service(const std::string& name, const std::string& description);
    bool uninstall_service(const std::string& name);
    int run_as_service(std::function<void()> service_main, std::function<void()> service_stop);

    // Run in foreground (console mode)
    int run_foreground(std::function<void()> service_main, std::function<void()> service_stop);

    void request_stop();
    bool should_stop() const;

private:
    ServiceManager() = default;
    std::atomic<bool> stop_requested_{false};

    static std::function<void()> s_stop_func_;

#ifdef PLATFORM_WINDOWS
    static void WINAPI service_main_win(DWORD argc, LPTSTR* argv);
    static void WINAPI service_ctrl_handler(DWORD ctrl_code);
    static std::function<void()> s_main_func_;
    static SERVICE_STATUS_HANDLE s_status_handle_;
    static SERVICE_STATUS s_status_;
#endif
};