idf_component_register(
  SRCS src/ds18b20.cpp src/record.cpp src/record_log.cpp
  INCLUDE_DIRS include)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra -Wconversion -Wshadow)
