set(TESTS ../../../tests)
idf_component_register(
  SRCS
    main.cpp
    simulated_board.cpp
    test_bench.cpp
    ${TESTS}/simulated_probes.cpp
    ${TESTS}/simulated_sx1262.cpp
    ${TESTS}/simulated_wire.cpp
  INCLUDE_DIRS . ${TESTS}
  PRIV_REQUIRES cold_chain_app cold_chain_model cold_chain_radio esp_driver_uart esp_platform
                esp_system esp_timer)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra)
