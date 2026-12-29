# Builds the device logic and its tests for a laptop. The firmware has its own ESP-IDF build.
cmake_minimum_required(VERSION 3.24)
project(cold_chain_host LANGUAGES C CXX)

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

# LiteRT for Microcontrollers runs the AI model. The board gets the same version from Espressif.
FetchContent_Declare(litert
  URL https://components-file.espressif.com/components/espressif/esp-tflite-micro/1.4.4/espressif__esp-tflite-micro-v1.4.4.zip
  URL_HASH SHA256=ffe90fa9cabceb1143d5b5759dca5e4af376978030700bb0c0232fea9fa5abc2
  SOURCE_SUBDIR not-used)  # its own CMakeLists.txt is for ESP-IDF
FetchContent_MakeAvailable(litert)
set(MODEL firmware/components/cold_chain_model)
file(STRINGS ${MODEL}/litert-sources.txt LITERT_SOURCES)
list(TRANSFORM LITERT_SOURCES PREPEND ${litert_SOURCE_DIR}/)
add_library(litert STATIC ${LITERT_SOURCES})
target_compile_definitions(litert PUBLIC TF_LITE_STATIC_MEMORY)
target_compile_options(litert PRIVATE -O2 -w)
target_include_directories(litert SYSTEM PUBLIC
  ${litert_SOURCE_DIR} ${litert_SOURCE_DIR}/third_party/flatbuffers/include)

# RadioLib drives the radio chip. The board gets the same version from Espressif's registry.
FetchContent_Declare(radiolib
  URL https://github.com/jgromes/RadioLib/archive/refs/tags/8.0.0.tar.gz
  URL_HASH SHA256=82e3c968da9e53d45d299935ff2deb519014184863d1213f7f9274d7772d60df
  SOURCE_SUBDIR not-used)  # its own CMakeLists.txt asks for C++20
FetchContent_MakeAvailable(radiolib)
file(GLOB_RECURSE RADIOLIB_SOURCES ${radiolib_SOURCE_DIR}/src/*.cpp)
list(FILTER RADIOLIB_SOURCES EXCLUDE REGEX "/src/hal/")
add_library(radiolib STATIC ${RADIOLIB_SOURCES})
# It copies 0 bytes from a null pointer for commands without data. That is harmless.
target_compile_options(radiolib PRIVATE -w -fno-sanitize=nonnull-attribute)
target_include_directories(radiolib SYSTEM PUBLIC ${radiolib_SOURCE_DIR}/src)

# TF-PSA-Crypto encrypts the radio messages. ESP-IDF comes with the same library on the board. 1.1 is
# its branch with long-term support.
FetchContent_Declare(psa_crypto
  URL https://github.com/Mbed-TLS/TF-PSA-Crypto/releases/download/tf-psa-crypto-1.1.2/tf-psa-crypto-1.1.2.tar.bz2
  URL_HASH SHA256=799764c15cebd0d8cc161c71f9601009b2992f471828739fb4d72573b87f8298
  SYSTEM EXCLUDE_FROM_ALL)
# It uses an old way to declare options, which only looks at the cache.
foreach(PART ENABLE_TESTING ENABLE_PROGRAMS GEN_FILES)
  set(${PART} OFF CACHE BOOL "In TF-PSA-Crypto" FORCE)
endforeach()
FetchContent_MakeAvailable(psa_crypto)

add_compile_options(-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror)

set(CORE firmware/components/cold_chain_core)
add_library(cold_chain_core
  ${CORE}/src/alarm.cpp
  ${CORE}/src/attention.cpp
  ${CORE}/src/battery.cpp
  ${CORE}/src/calibration.cpp
  ${CORE}/src/calibration_store.cpp
  ${CORE}/src/console.cpp
  ${CORE}/src/device.cpp
  ${CORE}/src/ds18b20.cpp
  ${CORE}/src/duty_cycle.cpp
  ${CORE}/src/forecast.cpp
  ${CORE}/src/guarded_predictor.cpp
  ${CORE}/src/history.cpp
  ${CORE}/src/host_records.cpp
  ${CORE}/src/lid.cpp
  ${CORE}/src/logger.cpp
  ${CORE}/src/lora.cpp
  ${CORE}/src/pairing.cpp
  ${CORE}/src/picture.cpp
  ${CORE}/src/pin_one_wire.cpp
  ${CORE}/src/radio_keys.cpp
  ${CORE}/src/radio_message.cpp
  ${CORE}/src/record.cpp
  ${CORE}/src/record_log.cpp
  ${CORE}/src/record_receiver.cpp
  ${CORE}/src/record_sender.cpp
  ${CORE}/src/screens.cpp
  ${CORE}/src/sealed_message.cpp
  ${CORE}/src/sharp_display.cpp
  ${CORE}/src/trip.cpp
  ${CORE}/src/trip_keeper.cpp)
target_include_directories(cold_chain_core PUBLIC ${CORE}/include)

add_library(cold_chain_model STATIC ${MODEL}/src/model_data.cpp ${MODEL}/src/model_predictor.cpp)
target_compile_options(cold_chain_model PRIVATE -O2)
target_include_directories(cold_chain_model PUBLIC ${MODEL}/include)
target_link_libraries(cold_chain_model PUBLIC cold_chain_core litert)

add_library(cold_chain_radio STATIC firmware/components/cold_chain_radio/src/lora_radio.cpp)
target_include_directories(cold_chain_radio PUBLIC firmware/components/cold_chain_radio/include)
target_link_libraries(cold_chain_radio PUBLIC cold_chain_core radiolib)

# The same file as on the board.
set(PLATFORM firmware/components/esp_platform)
add_library(cold_chain_cipher STATIC ${PLATFORM}/src/psa_aes_gcm.cpp)
target_include_directories(cold_chain_cipher PUBLIC ${PLATFORM}/include)
target_link_libraries(cold_chain_cipher PUBLIC cold_chain_core PRIVATE tfpsacrypto)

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

add_executable(cold_chain_forecast simulation/forecast.cpp tests/sha256_host.cpp)
target_include_directories(cold_chain_forecast PRIVATE tests)
target_link_libraries(cold_chain_forecast PRIVATE cold_chain_practice cold_chain_model)

add_executable(cold_chain_tests
  tests/alarm_test.cpp
  tests/attention_test.cpp
  tests/battery_test.cpp
  tests/calibration_store_test.cpp
  tests/calibration_test.cpp
  tests/console_test.cpp
  tests/cool_box_test.cpp
  tests/device_test.cpp
  tests/ds18b20_test.cpp
  tests/duty_cycle_test.cpp
  tests/forecast_score_test.cpp
  tests/forecast_test.cpp
  tests/guarded_predictor_test.cpp
  tests/host_records_test.cpp
  tests/lid_test.cpp
  tests/logger_test.cpp
  tests/lora_radio_test.cpp
  tests/lora_test.cpp
  tests/model_predictor_test.cpp
  tests/pin_one_wire_test.cpp
  tests/power_cut_test.cpp
  tests/practice_trip_test.cpp
  tests/radio_keys_test.cpp
  tests/radio_link_test.cpp
  tests/radio_message_test.cpp
  tests/record_log_test.cpp
  tests/record_test.cpp
  tests/sha256_host.cpp
  tests/sealed_message_test.cpp
  tests/sharp_display_test.cpp
  tests/simulated_flash.cpp
  tests/simulated_flash_test.cpp
  tests/simulated_lcd.cpp
  tests/simulated_radio.cpp
  tests/simulated_sx1262.cpp
  tests/simulated_wire.cpp
  tests/trip_keeper_test.cpp
  tests/trip_test.cpp)
target_link_libraries(cold_chain_tests PRIVATE cold_chain_practice cold_chain_model cold_chain_radio cold_chain_cipher GTest::gtest_main)

# A whole trip on simulated parts. The Python gateway starts it, and talks to it as to the board.
add_executable(cold_chain_trip
  simulation/trip.cpp
  simulation/trip_options.cpp
  tests/sha256_host.cpp
  tests/simulated_flash.cpp
  tests/simulated_radio.cpp)
target_include_directories(cold_chain_trip PRIVATE tests)
target_link_libraries(cold_chain_trip PRIVATE cold_chain_practice cold_chain_model cold_chain_cipher)

# The world around the firmware in the emulator. See firmware/emulator.
add_executable(cold_chain_bench
  simulation/bench.cpp
  simulation/emulator.cpp
  simulation/trip_options.cpp
  tests/sha256_host.cpp
  tests/simulated_flash.cpp
  tests/simulated_lcd.cpp)
target_include_directories(cold_chain_bench PRIVATE tests)
target_link_libraries(cold_chain_bench PRIVATE cold_chain_practice cold_chain_cipher)

if(NOT APPLE)
  find_package(OpenSSL REQUIRED)
  target_link_libraries(cold_chain_bench PRIVATE OpenSSL::Crypto)
  target_link_libraries(cold_chain_forecast PRIVATE OpenSSL::Crypto)
  target_link_libraries(cold_chain_tests PRIVATE OpenSSL::Crypto)
  target_link_libraries(cold_chain_trip PRIVATE OpenSSL::Crypto)
endif()

enable_testing()
include(GoogleTest)
gtest_discover_tests(cold_chain_tests)
