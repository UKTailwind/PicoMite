# The USB Wi-Fi adapter's firmware (usbwifi/dongle/main.c): a Pico W, or with -DPICO_BOARD=pico2_w a Pico 2 W.
#   cmake -G Ninja -S usbwifi/dongle -B build_dongle -DPICO_SDK_PATH=...   (pioasm needs a host compiler on the PATH)
#   then usbwifi_dongle.uf2, copied to the Pico W in BOOTSEL mode
cmake_minimum_required(VERSION 3.13)
if(NOT PICO_BOARD)
    set(PICO_BOARD pico_w)
endif()
include(pico_sdk_import.cmake)
# The flash at a quarter of the system clock, as the PicoMite's own builds have it: the SDK's half did not boot on the Pico W
# this was first tried on (a lockup before _reset_handler, 18 Dec 2026)
add_compile_definitions(PICO_FLASH_SPI_CLKDIV=4)
project(usbwifi_dongle C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

add_executable(usbwifi_dongle main.c usb_descriptors.c)
target_include_directories(usbwifi_dongle PRIVATE ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(usbwifi_dongle PRIVATE pico_stdlib pico_unique_id pico_cyw43_arch_lwip_poll tinyusb_device
                      pico_lwip_mbedtls pico_mbedtls hardware_vreg hardware_watchdog)
# The radio's PIO divided at run time, as the WebMite does it for its clock (main.c, clock_up)
target_compile_definitions(usbwifi_dongle PRIVATE CYW43_PIO_CLOCK_DIV_DYNAMIC=1)
# TinyUSB's interrupt path in RAM: the USB must not wait for the flash (the rest of the firmware, with lwIP and mbedTLS, is
# too big for the RP2040's RAM, and is not time critical: it runs from the main loop)
target_compile_definitions(usbwifi_dongle PRIVATE PICO_RP2040_USB_FAST_IRQ=1)
# malloc gives NULL when there is no memory, which main.c looks for (the default stops the chip)
target_compile_definitions(usbwifi_dongle PRIVATE PICO_MALLOC_PANIC=0)
pico_enable_stdio_uart(usbwifi_dongle 1)    # GP0 TX, GP1 RX: the debug probe's UART
pico_enable_stdio_usb(usbwifi_dongle 0)     # (the USB is TinyUSB's, for the network)
pico_add_extra_outputs(usbwifi_dongle)
