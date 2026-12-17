# 所有 target 共用的編譯選項。各 target 以 target_link_libraries(... bank_options) 取用。

set(BANK_SANITIZER "none" CACHE STRING "Sanitizer to enable: none, address, thread")
set_property(CACHE BANK_SANITIZER PROPERTY STRINGS none address thread)

add_library(bank_options INTERFACE)
target_compile_options(bank_options INTERFACE
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wnon-virtual-dtor -Werror)

if(BANK_SANITIZER STREQUAL "address")
  set(bank_sanitizer_flags -fsanitize=address,undefined -fno-sanitize-recover=all)
elseif(BANK_SANITIZER STREQUAL "thread")
  set(bank_sanitizer_flags -fsanitize=thread)
elseif(NOT BANK_SANITIZER STREQUAL "none")
  message(FATAL_ERROR "Unknown BANK_SANITIZER: ${BANK_SANITIZER}")
endif()

if(bank_sanitizer_flags)
  target_compile_options(bank_options INTERFACE ${bank_sanitizer_flags} -fno-omit-frame-pointer)
  target_link_options(bank_options INTERFACE ${bank_sanitizer_flags})
endif()
