cmake_minimum_required(VERSION 3.22)
project(password_keeper VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(PK_BUILD_SIM      "Build firmware logic against the host simulator" ON)
option(PK_BUILD_FIRMWARE "Cross-build STM32F4 ELF images (arm-none-eabi)"  OFF)
set(PK_VENDOR_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor" CACHE PATH
    "cryptoauthlib/tinyusb/CMSIS source tree")

set(PK_WARN -Wall -Wextra -Wpedantic)

# ---------------------------------------------------------------------------
# Pure, vendor-independent core: protocol, layouts, PIN policy, status strings
# ---------------------------------------------------------------------------
add_library(pk_common STATIC
    src/common/pk_status.c
    src/common/pk_protocol.c
    src/common/pk_layouts.c
    src/common/pk_policy.c)
target_include_directories(pk_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(pk_common PRIVATE ${PK_WARN})

# ---------------------------------------------------------------------------
# Host simulation: two ATECC608B test doubles + in-process SPI mailbox
# ---------------------------------------------------------------------------
if(PK_BUILD_SIM)
    add_library(pk_sim STATIC
        src/sim/pk_se_sim.c
        src/sim/pk_hw_sim.c
        src/sim/pk_serial_sim.c)
    target_include_directories(pk_sim PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/sim
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/fw)
    target_link_libraries(pk_sim PUBLIC pk_common)
    target_compile_definitions(pk_sim PUBLIC PK_HOST_SIM=1)
    target_compile_options(pk_sim PRIVATE ${PK_WARN})

    # THE SAME firmware sources are compiled here -- no stubs, no duplication.
    add_library(pk_fw_logic STATIC
        fw/main/app.c
        fw/main/link_master.c
        fw/card/app.c
        fw/card/import.c
        fw/card/link_slave.c
        fw/card/pin.c
        fw/card/vault.c)
    target_link_libraries(pk_fw_logic PUBLIC pk_sim)
    target_compile_definitions(pk_fw_logic PUBLIC PK_HOST_SIM=1)
    target_compile_options(pk_fw_logic PRIVATE ${PK_WARN})
endif()

# ---------------------------------------------------------------------------
# Cross firmware (requires arm-none-eabi-gcc + vendored dependencies)
# ---------------------------------------------------------------------------
if(PK_BUILD_FIRMWARE)
    enable_language(ASM)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/deps.cmake)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/stm32f4.cmake)
    pk_add_firmware(fw_main  "MAIN" fw/main/STM32F407.ld)
    pk_add_firmware(fw_card  "CARD" fw/card/STM32F411.ld)
endif()

# ---------------------------------------------------------------------------
# Unit / integration tests (host gcc + CTest)
# ---------------------------------------------------------------------------
if(PK_BUILD_SIM)
    enable_testing()
    foreach(t test_layout test_protocol test_policy test_integration)
        add_executable(${t} tests/${t}.c)
        if(${t} STREQUAL test_integration)
            target_link_libraries(${t} PRIVATE pk_fw_logic)
        else()
            target_link_libraries(${t} PRIVATE pk_common)
        endif()
        target_include_directories(${t} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/include
            ${CMAKE_CURRENT_SOURCE_DIR}/src
            ${CMAKE_CURRENT_SOURCE_DIR}/src/sim
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${CMAKE_CURRENT_SOURCE_DIR}/fw
            ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_options(${t} PRIVATE ${PK_WARN})
        add_test(NAME ${t} COMMAND ${t})
    endforeach()
endif()
