cmake_minimum_required(VERSION 3.24)
project(pqrs_signal_slot LANGUAGES CXX)

add_library(pqrs_signal_slot INTERFACE)
add_library(pqrs::signal_slot ALIAS pqrs_signal_slot)
target_compile_features(pqrs_signal_slot INTERFACE cxx_std_23)
target_include_directories(pqrs_signal_slot INTERFACE include)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests/src)
endif()
