function(pk_add_firmware target board ld_file)
    set(src
        fw/shared/startup_stm32f4.S
        fw/shared/system_stm32f4.c
        fw/shared/pk_se_atca.c
        fw/shared/atca_hal_stm32.c
        fw/shared/pk_hw_stm32.c
        src/common/pk_status.c
        src/common/pk_protocol.c
        src/common/pk_layouts.c
        src/common/pk_policy.c)

    if(board STREQUAL "MAIN")
        list(APPEND src
            fw/main/main.c fw/main/app.c fw/main/link_master.c
            fw/main/display.c fw/main/hid.c ${PK_TINYUSB_SOURCES})
        set(usb_def CFG_TUSB_MCU=OPT_MCU_STM32F4)
        set(mcu_def STM32F407xx)
        set(board_def PK_MAIN_BOARD=1)
        set(clock_def PK_SYSCLK_HZ=168000000u)
    else()
        list(APPEND src
            fw/card/main.c fw/card/app.c fw/card/import.c fw/card/link_slave.c
            fw/card/pin.c fw/card/vault.c
            fw/shared/pk_serial_stm32.c)
        set(mcu_def STM32F411xE)
        set(board_def PK_MAIN_BOARD=0)
        set(clock_def PK_SYSCLK_HZ=96000000u)
    endif()

    add_executable(${target} ${src})
    target_link_libraries(${target} PRIVATE pk_vendor)
    target_include_directories(${target} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/fw
        ${CMAKE_CURRENT_SOURCE_DIR}/fw/shared)
    target_compile_definitions(${target} PRIVATE
        ${mcu_def} ${board_def} ${clock_def} ${usb_def}
        PK_TARGET_STM32=1 PK_DISPLAY_SSD1306=1)
    target_compile_options(${target} PRIVATE -Wall -Wextra)
    target_link_options(${target} PRIVATE
        -nostartfiles
        "-T${CMAKE_CURRENT_SOURCE_DIR}/${ld_file}"
        "-Wl,-Map=${CMAKE_BINARY_DIR}/${target}.map")

    set_target_properties(${target} PROPERTIES OUTPUT_NAME "${target}" SUFFIX ".elf")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${target}>
                ${CMAKE_BINARY_DIR}/${target}.hex
        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${target}>
                ${CMAKE_BINARY_DIR}/${target}.bin
        COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${target}>
        COMMENT "Generating ${target}.hex / .bin")
endfunction()
