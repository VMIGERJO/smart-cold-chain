idf_component_register(
  SRCS
    src/calibration.cpp
    src/calibration_store.cpp
    src/ds18b20.cpp
    src/duty_cycle.cpp
    src/lora.cpp
    src/radio_message.cpp
    src/record.cpp
    src/record_log.cpp
    src/record_receiver.cpp
    src/record_sender.cpp
  INCLUDE_DIRS include)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra -Wconversion -Wshadow)
