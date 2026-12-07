cmake_minimum_required(VERSION 3.24)
project(signal_slot_consumer LANGUAGES CXX)

add_subdirectory("${SIGNAL_SLOT_SOURCE_DIR}" signal_slot)

if(NOT TARGET pqrs::signal_slot)
  message(FATAL_ERROR "The signal-slot library target is missing")
endif()

if(TARGET signal_slot_test)
  message(FATAL_ERROR "The signal-slot tests were added to the consumer project")
endif()

add_executable(consumer main.cpp)
target_compile_options(consumer PRIVATE -Wall -Werror -O2)
target_link_libraries(consumer PRIVATE pqrs::signal_slot)
