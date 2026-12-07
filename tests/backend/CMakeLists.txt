cmake_minimum_required(VERSION 3.16)
project(EvmKeystoreUiBackendTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core RemoteObjects Test)

# The backend's own source, built against fakes of the SDK the builder generates (fakes/).
add_library(backend STATIC
    ../../src/evm_keystore_ui_backend.h
    ../../src/evm_keystore_ui_backend.cpp)
qt6_add_repc_sources(backend ../../src/evm_keystore_ui.rep)
# fakes/ first: it stands in for the generated logos_sdk.h. The binary dir has the repc header.
target_include_directories(backend BEFORE PUBLIC fakes ../../src ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(backend PUBLIC Qt6::Core Qt6::RemoteObjects)
# The requests waiting behind the sheet are checked every 50 ms, not every 15 s, and an unload
# waits 200 ms, not 2 s, for an approve_access (the fakes take no timeout).
target_compile_definitions(backend PRIVATE EVM_KEYSTORE_WAITING_CHECK_MS=50 EVM_KEYSTORE_UNLOAD_CALL_MS=200)

add_executable(lifecycle_test lifecycle_test.cpp)
target_link_libraries(lifecycle_test PRIVATE backend Qt6::Test)
