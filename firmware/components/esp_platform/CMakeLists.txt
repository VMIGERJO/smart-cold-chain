idf_component_register(
  SRCS
    src/adc_battery.cpp
    src/chip_clock.cpp
    src/gpio_wire_pin.cpp
    src/nvs_probe_numbers.cpp
    src/partition_flash.cpp
    src/psa_aes_gcm.cpp
    src/psa_sha256.cpp
    src/spi_display_port.cpp
    src/usb_lines.cpp
  INCLUDE_DIRS include
  REQUIRES cold_chain_core esp_adc esp_driver_gpio esp_driver_spi esp_partition esp_timer
  PRIV_REQUIRES esp_driver_usb_serial_jtag esp_rom esp_system mbedtls nvs_flash)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra)
