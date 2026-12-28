idf_component_register(
  SRCS src/partition_flash.cpp src/psa_sha256.cpp
  INCLUDE_DIRS include
  REQUIRES cold_chain_core esp_partition
  PRIV_REQUIRES mbedtls)
