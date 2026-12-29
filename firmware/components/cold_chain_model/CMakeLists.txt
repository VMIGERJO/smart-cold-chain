idf_component_register(
  SRCS src/model_data.cpp src/model_predictor.cpp
  INCLUDE_DIRS include
  REQUIRES cold_chain_core espressif__esp-tflite-micro)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra)
