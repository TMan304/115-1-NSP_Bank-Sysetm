# bank_common（.so）：server 與 client 共用的基礎、協定與 socket 封裝。
add_library(bank_common SHARED
  common/crc32.cc
  common/error.cc
  common/log.cc
  common/option_parser.cc
  common/types.cc
  net/frame_stream.cc
  net/socket.cc
  protocol/frame.cc
  protocol/messages.cc)
target_include_directories(bank_common PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(bank_common PUBLIC Threads::Threads PRIVATE bank_options)

# bank_ledger（.a）：帳本、WAL、snapshot 與 shared memory，只有 server 使用。
add_library(bank_ledger STATIC
  ledger/failpoint.cc
  ledger/file_util.cc
  ledger/ledger.cc
  ledger/shared_region.cc
  ledger/snapshot.cc
  ledger/storage.cc
  ledger/transaction_engine.cc
  ledger/wal.cc)
target_link_libraries(bank_ledger PUBLIC bank_common PRIVATE bank_options)

# bank_client（.a）：會自動重連與安全重送的 client，供 CLI、壓測與測試使用。
add_library(bank_client STATIC client/bank_client.cc)
target_link_libraries(bank_client PUBLIC bank_common PRIVATE bank_options)

install(TARGETS bank_common
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT common)
