# Trading Service

A cross-platform C++ trading application with a built-in web interface.

## Features

- **Cross-platform**: Windows, Linux, macOS
- **Runs as a service**: Windows Service, Linux systemd, macOS launchd
- **Web interface**: Real-time stock watchlist, buy/sell buttons, order history
- **Broker abstraction**: Pluggable broker interface (IB skeleton + simulated broker)
- **Stock scanner**: Configurable scan interval (default 15s)
- **Paper trading**: Built-in simulated broker for testing

## Building

### Prerequisites
- CMake 3.16+
- C++17 compiler (GCC 8+, Clang 10+, MSVC 2019+)

### Build Steps

```bash
mkdir build && cd build
cmake .. -DUSE_SIMULATED_BROKER=ON
cmake --build . --config Release