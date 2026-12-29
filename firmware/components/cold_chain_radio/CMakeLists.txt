idf_component_register(
  SRCS src/lora_radio.cpp
  INCLUDE_DIRS include
  REQUIRES cold_chain_core jgromes__radiolib)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra)
