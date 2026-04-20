#include "service/service_manager.h"

#include <iostream>
#include <csignal>
#include <thread>
#include <chrono>

#ifdef PLATFORM_WINDOWS
#include <windows.h>
#else
#include <unistd.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <cstdlib>
#include <cstring>
#endif

// Static members
std::function<void()> ServiceManager::s_stop_func_;

#ifdef PLATFORM_WINDOWS
std::function<void()> ServiceManager::s_main_func_;
SERVICE_STATUS_HANDLE ServiceManager::s_status_handle_ = nullptr;
SERVICE_STATUS ServiceManager::s_status_ = {};
#endif

ServiceManager& ServiceManager::instance() {
    static ServiceManager inst;
    return inst;
}

void ServiceManager::request_stop() {
    stop_requested_ = true;
}

bool ServiceManager::should_stop() const {
    return stop_requested_;
}

// ─── Foreground mode (all platforms) ─────────────────────

static ServiceManager* g_instance = nullptr;

void signal_handler(int sig) {
    (void)sig;
    std::cout << "\n[Service] Received shutdown signal..." << std::endl;
    if (g_instance) {
        g_instance->request_stop();
    }
    if (ServiceManager::s_stop_func_) {
        ServiceManager::s_stop_func_();
    }
}

int ServiceManager::run_foreground(std::function<void()> service_main,
                                     std::function<void()> service_stop) {
    g_instance = this;
    s_stop_func_ = service_stop;

    // Set up signal handling
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);
#ifdef PLATFORM_WINDOWS
    std::signal(SIGBREAK, signal_handler);
#endif

    std::cout << "[Service] Running in foreground mode" << std::endl;
    std::cout << "[Service] Press Ctrl+C to stop" << std::endl;

    service_main();
    return 0;
}

// ─── Platform-specific service/daemon ────────────────────

#ifdef PLATFORM_WINDOWS

void WINAPI ServiceManager::service_ctrl_handler(DWORD ctrl_code) {
    switch (ctrl_code) {
        case SERVICE_CONTROL_STOP:
        case SERVICE_CONTROL_SHUTDOWN:
            s_status_.dwCurrentState = SERVICE_STOP_PENDING;
            SetServiceStatus(s_status_handle_, &s_status_);
            if (s_stop_func_) s_stop_func_();
            break;
        default:
            break;
    }
}

void WINAPI ServiceManager::service_main_win(DWORD argc, LPTSTR* argv) {
    s_status_handle_ = RegisterServiceCtrlHandler("TradingService", service_ctrl_handler);
    if (!s_status_handle_) return;

    s_status_.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    s_status_.dwCurrentState = SERVICE_RUNNING;
    s_status_.dwControlsAccepted = SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN;
    SetServiceStatus(s_status_handle_, &s_status_);

    if (s_main_func_) s_main_func_();

    s_status_.dwCurrentState = SERVICE_STOPPED;
    SetServiceStatus(s_status_handle_, &s_status_);
}

int ServiceManager::run_as_service(std::function<void()> service_main,
                                    std::function<void()> service_stop) {
    s_main_func_ = service_main;
    s_stop_func_ = service_stop;

    SERVICE_TABLE_ENTRY service_table[] = {
        { (LPSTR)"TradingService", (LPSERVICE_MAIN_FUNCTION)service_main_win },
        { nullptr, nullptr }
    };

    if (!StartServiceCtrlDispatcher(service_table)) {
        DWORD err = GetLastError();
        if (err == ERROR_FAILED_SERVICE_CONTROLLER_CONNECT) {
            std::cout << "[Service] Not running as Windows service, using foreground mode" << std::endl;
            return run_foreground(service_main, service_stop);
        }
        std::cerr << "[Service] StartServiceCtrlDispatcher failed: " << err << std::endl;
        return 1;
    }

    return 0;
}

bool ServiceManager::install_service(const std::string& name, const std::string& description) {
    char path[MAX_PATH];
    GetModuleFileName(nullptr, path, MAX_PATH);

    SC_HANDLE scm = OpenSCManager(nullptr, nullptr, SC_MANAGER_CREATE_SERVICE);
    if (!scm) {
        std::cerr << "[Service] Cannot open SCM (run as Administrator)" << std::endl;
        return false;
    }

    std::string cmd = std::string(path) + " --service";
    SC_HANDLE svc = CreateService(scm, name.c_str(), name.c_str(),
        SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START,
        SERVICE_ERROR_NORMAL, cmd.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr);

    if (!svc) {
        std::cerr << "[Service] CreateService failed: " << GetLastError() << std::endl;
        CloseServiceHandle(scm);
        return false;
    }

    SERVICE_DESCRIPTION sd;
    sd.lpDescription = (LPSTR)description.c_str();
    ChangeServiceConfig2(svc, SERVICE_CONFIG_DESCRIPTION, &sd);

    std::cout << "[Service] Service installed: " << name << std::endl;
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return true;
}

bool ServiceManager::uninstall_service(const std::string& name) {
    SC_HANDLE scm = OpenSCManager(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
    if (!scm) {
        std::cerr << "[Service] Cannot open SCM (run as Administrator)" << std::endl;
        return false;
    }

    SC_HANDLE svc = OpenService(scm, name.c_str(), DELETE | SERVICE_STOP);
    if (!svc) {
        std::cerr << "[Service] Cannot open service" << std::endl;
        CloseServiceHandle(scm);
        return false;
    }

    SERVICE_STATUS status;
    ControlService(svc, SERVICE_CONTROL_STOP, &status);
    DeleteService(svc);

    std::cout << "[Service] Service uninstalled: " << name << std::endl;
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return true;
}

#else // Linux / macOS

int ServiceManager::run_as_service(std::function<void()> service_main,
                                    std::function<void()> service_stop) {
    // Fork to create daemon
    pid_t pid = fork();
    if (pid < 0) {
        std::cerr << "[Service] Fork failed" << std::endl;
        return 1;
    }
    if (pid > 0) {
        // Parent exits
        std::cout << "[Service] Daemon started with PID " << pid << std::endl;
        return 0;
    }

    // Child continues as daemon
    setsid();

    // Second fork
    pid = fork();
    if (pid < 0) exit(1);
    if (pid > 0) exit(0);

    // Set file permissions
    umask(0);

    // Change to root directory
    if (chdir("/") < 0) {
        // Non-fatal, just continue
    }

    // Close standard file descriptors
    close(STDIN_FILENO);
    close(STDOUT_FILENO);
    close(STDERR_FILENO);

    // Redirect to /dev/null
    open("/dev/null", O_RDONLY);
    open("/dev/null", O_WRONLY);
    open("/dev/null", O_RDWR);

    s_stop_func_ = service_stop;
    g_instance = this;

    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    service_main();
    return 0;
}

bool ServiceManager::install_service(const std::string& name, const std::string& description) {
#ifdef PLATFORM_LINUX
    // Create systemd service file
    std::string service_content =
        "[Unit]\n"
        "Description=" + description + "\n"
        "After=network.target\n\n"
        "[Service]\n"
        "Type=simple\n"
        "ExecStart=/usr/local/bin/" + name + "\n"
        "Restart=always\n"
        "RestartSec=5\n"
        "User=root\n\n"
        "[Install]\n"
        "WantedBy=multi-user.target\n";

    std::string path = "/etc/systemd/system/" + name + ".service";
    FILE* f = fopen(path.c_str(), "w");
    if (!f) {
        std::cerr << "[Service] Cannot create systemd service file (run as root)" << std::endl;
        return false;
    }
    fprintf(f, "%s", service_content.c_str());
    fclose(f);

    system("systemctl daemon-reload");
    std::cout << "[Service] Systemd service created: " << path << std::endl;
    std::cout << "[Service] Run: systemctl enable " << name << " && systemctl start " << name << std::endl;
    return true;
#elif defined(PLATFORM_MACOS)
    // Create launchd plist
    std::string plist_content =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
        "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n"
        "<dict>\n"
        "    <key>Label</key>\n"
        "    <string>com.trading." + name + "</string>\n"
        "    <key>ProgramArguments</key>\n"
        "    <array>\n"
        "        <string>/usr/local/bin/" + name + "</string>\n"
        "    </array>\n"
        "    <key>RunAtLoad</key>\n"
        "    <true/>\n"
        "    <key>KeepAlive</key>\n"
        "    <true/>\n"
        "</dict>\n"
        "</plist>\n";

    std::string path = "/Library/LaunchDaemons/com.trading." + name + ".plist";
    FILE* f = fopen(path.c_str(), "w");
    if (!f) {
        std::cerr << "[Service] Cannot create plist (run as root)" << std::endl;
        return false;
    }
    fprintf(f, "%s", plist_content.c_str());
    fclose(f);

    std::cout << "[Service] LaunchDaemon plist created: " << path << std::endl;
    std::cout << "[Service] Run: launchctl load " << path << std::endl;
    return true;
#else
    std::cerr << "[Service] install_service not supported on this platform" << std::endl;
    return false;
#endif
}

bool ServiceManager::uninstall_service(const std::string& name) {
#ifdef PLATFORM_LINUX
    std::string path = "/etc/systemd/system/" + name + ".service";
    std::string cmd = "systemctl stop " + name + " 2>/dev/null; systemctl disable " + name + " 2>/dev/null";
    system(cmd.c_str());
    remove(path.c_str());
    system("systemctl daemon-reload");
    std::cout << "[Service] Service uninstalled: " << name << std::endl;
    return true;
#elif defined(PLATFORM_MACOS)
    std::string path = "/Library/LaunchDaemons/com.trading." + name + ".plist";
    std::string cmd = "launchctl unload " + path + " 2>/dev/null";
    system(cmd.c_str());
    remove(path.c_str());
    std::cout << "[Service] Service uninstalled: " << name << std::endl;
    return true;
#else
    return false;
#endif
}

#endif