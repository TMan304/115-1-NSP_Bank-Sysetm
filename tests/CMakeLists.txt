find_package(GTest REQUIRED)
include(GoogleTest)

# Worker process 若觸發 sanitizer，可能因為 recovery 與 client 重試而沒有讓測試
# 失敗，所以另外檢查輸出中是否有 sanitizer 的報告。
set(sanitizer_report "Sanitizer:|runtime error:")

# Unit test：不啟動 server，直接測試各 library。
add_executable(unit_tests
  unit/common_test.cc
  unit/connection_test.cc
  unit/frame_test.cc
  unit/ledger_test.cc
  unit/messages_test.cc
  unit/request_handler_test.cc
  unit/storage_test.cc
  unit/transaction_engine_test.cc)
target_include_directories(unit_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(unit_tests PRIVATE
  bank_server_core bank_options GTest::gtest GTest::gtest_main)

# Integration test：啟動真正的 bank-server，經由 TCP 測試。
add_executable(integration_tests
  integration/crash_recovery_test.cc
  integration/lifecycle_test.cc
  integration/protocol_test.cc
  integration/stress_test.cc
  support/server_process.cc)
target_include_directories(integration_tests PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(integration_tests PRIVATE
  BANK_SERVER_PATH="$<TARGET_FILE:bank-server>"
  BANK_BENCHMARK_PATH="$<TARGET_FILE:bank-benchmark>")
target_link_libraries(integration_tests PRIVATE
  bank_client bank_options GTest::gtest GTest::gtest_main)
add_dependencies(integration_tests bank-server bank-benchmark)

gtest_discover_tests(unit_tests PROPERTIES
  LABELS unit TIMEOUT 60 FAIL_REGULAR_EXPRESSION "${sanitizer_report}")
gtest_discover_tests(integration_tests TEST_FILTER "-Stress*" PROPERTIES
  LABELS integration TIMEOUT 60 FAIL_REGULAR_EXPRESSION "${sanitizer_report}")
gtest_discover_tests(integration_tests TEST_FILTER "Stress*" PROPERTIES
  LABELS stress TIMEOUT 180 RUN_SERIAL ON
  FAIL_REGULAR_EXPRESSION "${sanitizer_report}")
