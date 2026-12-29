idf_component_register(
  SRCS
    src/alarm.cpp
    src/attention.cpp
    src/calibration.cpp
    src/calibration_store.cpp
    src/console.cpp
    src/device.cpp
    src/ds18b20.cpp
    src/duty_cycle.cpp
    src/forecast.cpp
    src/guarded_predictor.cpp
    src/history.cpp
    src/host_records.cpp
    src/logger.cpp
    src/lora.cpp
    src/picture.cpp
    src/pin_one_wire.cpp
    src/radio_message.cpp
    src/record.cpp
    src/record_log.cpp
    src/record_receiver.cpp
    src/record_sender.cpp
    src/sharp_display.cpp
    src/trip.cpp
    src/trip_keeper.cpp
  INCLUDE_DIRS include)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra -Wconversion -Wshadow)
