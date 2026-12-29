# Builds the device logic and its tests for a laptop. The firmware has its own ESP-IDF build.
cmake_minimum_required(VERSION 3.24)
project(cold_chain_host LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(COLD_CHAIN_SANITIZE "Stop on memory errors and undefined behaviour" ON)
if(COLD_CHAIN_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined)
endif()

include(FetchContent)
FetchContent_Declare(googletest
  URL https://github.com/google/googletest/releases/download/v1.18.0/googletest-1.18.0.tar.gz
  URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
  SYSTEM)
set(INSTALL_GTEST OFF)
FetchContent_MakeAvailable(googletest)

add_compile_options(-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror)

set(CORE firmware/components/cold_chain_core)
add_library(cold_chain_core
  ${CORE}/src/alarm.cpp
  ${CORE}/src/calibration.cpp
  ${CORE}/src/calibration_store.cpp
  ${CORE}/src/ds18b20.cpp
  ${CORE}/src/duty_cycle.cpp
  ${CORE}/src/forecast.cpp
  ${CORE}/src/history.cpp
  ${CORE}/src/host_records.cpp
  ${CORE}/src/logger.cpp
  ${CORE}/src/lora.cpp
  ${CORE}/src/radio_message.cpp
  ${CORE}/src/record.cpp
  ${CORE}/src/record_log.cpp
  ${CORE}/src/record_receiver.cpp
  ${CORE}/src/record_sender.cpp
  ${CORE}/src/trip.cpp
  ${CORE}/src/trip_keeper.cpp)
target_include_directories(cold_chain_core PUBLIC ${CORE}/include)

# The simulated cool box, and trips with it to practise a prediction on.
add_library(cold_chain_practice STATIC
  simulation/cool_box.cpp
  simulation/forecast_score.cpp
  simulation/practice_files.cpp
  simulation/practice_trip.cpp
  tests/simulated_probes.cpp)
# Thousands of simulated hours, so this part is worth optimising.
target_compile_options(cold_chain_practice PRIVATE -O2)
target_include_directories(cold_chain_practice PUBLIC simulation PRIVATE tests)
target_link_libraries(cold_chain_practice PUBLIC cold_chain_core)

add_executable(cold_chain_practice_trips simulation/practice_trips.cpp)
target_link_libraries(cold_chain_practice_trips PRIVATE cold_chain_practice)

add_executable(cold_chain_forecast simulation/forecast.cpp)
target_link_libraries(cold_chain_forecast PRIVATE cold_chain_practice)

add_executable(cold_chain_tests
  tests/alarm_test.cpp
  tests/calibration_store_test.cpp
  tests/calibration_test.cpp
  tests/cool_box_test.cpp
  tests/ds18b20_test.cpp
  tests/duty_cycle_test.cpp
  tests/host_records_test.cpp
  tests/logger_test.cpp
  tests/lora_test.cpp
  tests/power_cut_test.cpp
  tests/practice_trip_test.cpp
  tests/radio_link_test.cpp
  tests/radio_message_test.cpp
  tests/record_log_test.cpp
  tests/record_test.cpp
  tests/sha256_host.cpp
  tests/simulated_flash.cpp
  tests/simulated_flash_test.cpp
  tests/simulated_radio.cpp
  tests/trip_keeper_test.cpp
  tests/trip_test.cpp)
target_link_libraries(cold_chain_tests PRIVATE cold_chain_practice GTest::gtest_main)

# A whole trip on simulated parts. The Python gateway starts it, and talks to it as to the board.
add_executable(cold_chain_trip
  simulation/trip.cpp
  tests/sha256_host.cpp
  tests/simulated_flash.cpp
  tests/simulated_radio.cpp)
target_include_directories(cold_chain_trip PRIVATE tests)
target_link_libraries(cold_chain_trip PRIVATE cold_chain_practice)

if(NOT APPLE)
  find_package(OpenSSL REQUIRED)
  target_link_libraries(cold_chain_tests PRIVATE OpenSSL::Crypto)
  target_link_libraries(cold_chain_trip PRIVATE OpenSSL::Crypto)
endif()

enable_testing()
include(GoogleTest)
gtest_discover_tests(cold_chain_tests)
