cmake_minimum_required(VERSION 3.16)
project(TradeBot9001 VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Options
option(USE_SIMULATED_BROKER "Use simulated broker instead of real IB connection" ON)

# Platform detection
if(WIN32)
    add_definitions(-DPLATFORM_WINDOWS)
    add_definitions(-D_WIN32_WINNT=0x0601)
    add_definitions(-DNOMINMAX)
elseif(APPLE)
    add_definitions(-DPLATFORM_MACOS)
elseif(UNIX)
    add_definitions(-DPLATFORM_LINUX)
endif()

# Find threads
find_package(Threads REQUIRED)

# ─── Fetch dependencies ───
include(FetchContent)

# httplib (header-only HTTP server)
FetchContent_Declare(
    httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG v0.14.3
)
FetchContent_MakeAvailable(httplib)

# nlohmann/json
FetchContent_Declare(
    json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
)
FetchContent_MakeAvailable(json)

# ─── Sources ───
set(SOURCES
    src/main.cpp
    src/broker/interactive_brokers.cpp
    src/broker/simulated_broker.cpp
    src/core/stock_scanner.cpp
    src/core/trading_engine.cpp
    src/core/config.cpp
    src/service/service_manager.cpp
    src/web/web_server.cpp
)

add_executable(${PROJECT_NAME} ${SOURCES})

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    Threads::Threads
    httplib::httplib
    nlohmann_json::nlohmann_json
)

if(USE_SIMULATED_BROKER)
    target_compile_definitions(${PROJECT_NAME} PRIVATE USE_SIMULATED_BROKER)
endif()

# Platform-specific libraries
if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE ws2_32 advapi32)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(${PROJECT_NAME} PRIVATE dl)
endif()

# Install
install(TARGETS ${PROJECT_NAME} DESTINATION bin)
install(DIRECTORY data/ DESTINATION share/${PROJECT_NAME})
