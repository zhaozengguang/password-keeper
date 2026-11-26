# Vendor dependency wiring. The supplied vendor/ source tree is built directly
# for the ARM target; no prebuilt host libraries are required.
if(NOT PK_VENDOR_DIR OR NOT IS_DIRECTORY "${PK_VENDOR_DIR}")
    message(FATAL_ERROR
        "PK_BUILD_FIRMWARE=ON requires a vendor tree containing cryptoauthlib/, "
        "tinyusb/, CMSIS_5/ and cmsis-device-f4/.")
endif()

set(PK_ATCA_SRC     "${PK_VENDOR_DIR}/cryptoauthlib")
set(PK_TINYUSB_SRC  "${PK_VENDOR_DIR}/tinyusb/src")
set(PK_CMSIS_INC    "${PK_VENDOR_DIR}/CMSIS_5/CMSIS/Core/Include")
set(PK_CMSIS_DEV    "${PK_VENDOR_DIR}/cmsis-device-f4/Include")

foreach(p ${PK_ATCA_SRC} ${PK_TINYUSB_SRC} ${PK_CMSIS_INC} ${PK_CMSIS_DEV})
    if(NOT IS_DIRECTORY "${p}")
        message(FATAL_ERROR "Missing vendor directory: ${p}")
    endif()
endforeach()

# CryptoAuthLib options. Device logic runs in the ATECC; this keeps the MCU
# footprint small and uses only the I2C HAL interface.
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SETUP_INSTALLER OFF CACHE BOOL "" FORCE)
set(ATCA_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(ATCA_HAL_I2C ON CACHE BOOL "" FORCE)
set(ATCA_HAL_CUSTOM OFF CACHE BOOL "" FORCE)
set(ATCA_ATECC608_SUPPORT ON CACHE BOOL "" FORCE)
set(ATCA_NO_HEAP ON CACHE BOOL "" FORCE)
set(ATCA_USE_ATCAB_FUNCTIONS ON CACHE BOOL "" FORCE)
set(ATCA_ENABLE_DEPRECATED OFF CACHE BOOL "" FORCE)
set(ATCA_CHECK_PARAMS_EN OFF CACHE BOOL "" FORCE)
set(ATCA_PRINTF OFF CACHE BOOL "" FORCE)
set(ATCA_PKCS11 OFF CACHE BOOL "" FORCE)
set(ATCA_MBEDTLS OFF CACHE BOOL "" FORCE)
set(ATCA_OPENSSL OFF CACHE BOOL "" FORCE)
set(ATCA_WOLFSSL OFF CACHE BOOL "" FORCE)

add_subdirectory("${PK_ATCA_SRC}" "${CMAKE_BINARY_DIR}/cryptoauth-build" EXCLUDE_FROM_ALL)

add_library(pk_vendor INTERFACE)
target_include_directories(pk_vendor INTERFACE
    "${PK_TINYUSB_SRC}"
    "${PK_CMSIS_INC}"
    "${PK_CMSIS_DEV}")
target_link_libraries(pk_vendor INTERFACE cryptoauth)

# TinyUSB sources used by each firmware executable. All non-enabled USB classes
# compile away via tusb_config.h.
set(PK_TINYUSB_SOURCES
    ${PK_TINYUSB_SRC}/tusb.c
    ${PK_TINYUSB_SRC}/common/tusb_fifo.c
    ${PK_TINYUSB_SRC}/device/usbd.c
    ${PK_TINYUSB_SRC}/device/usbd_control.c
    ${PK_TINYUSB_SRC}/class/hid/hid_device.c
    ${PK_TINYUSB_SRC}/portable/synopsys/dwc2/dcd_dwc2.c)
