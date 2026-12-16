# Server 的實作獨立成 library，讓 unit test 可以直接連結。
add_library(bank_server_core STATIC
  server/connection.cc
  server/master.cc
  server/request_handler.cc
  server/server_config.cc
  server/worker.cc)
target_include_directories(bank_server_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(bank_server_core PUBLIC bank_ledger PRIVATE bank_options)

add_executable(bank-server server/main.cc)
target_link_libraries(bank-server PRIVATE bank_server_core bank_options)

add_executable(bank-client client/main.cc client/commands.cc)
target_link_libraries(bank-client PRIVATE bank_client bank_options)

add_executable(bank-benchmark
  benchmark/main.cc
  benchmark/load_generator.cc
  benchmark/report.cc
  benchmark/timeline.cc)
target_link_libraries(bank-benchmark PRIVATE bank_client bank_options)

install(TARGETS bank-server RUNTIME COMPONENT server)
install(TARGETS bank-client RUNTIME COMPONENT client)
install(TARGETS bank-benchmark RUNTIME COMPONENT bench)
