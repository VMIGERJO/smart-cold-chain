idf_component_register(
  SRCS src/logger_app.cpp src/signals_task.cpp
  INCLUDE_DIRS include
  REQUIRES cold_chain_core cold_chain_radio
  PRIV_REQUIRES cold_chain_model esp_hw_support esp_platform esp_pm esp_system esp_timer nvs_flash)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra)
