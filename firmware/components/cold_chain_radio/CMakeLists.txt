idf_component_register(
  SRCS src/board_radio.cpp src/lora_radio.cpp
  INCLUDE_DIRS include
  REQUIRES cold_chain_core jgromes__radiolib esp_driver_gpio esp_driver_spi)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra)
