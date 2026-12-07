cmake_minimum_required(VERSION 3.24)
project(pqrs_signal_slot_example LANGUAGES CXX)

add_executable(example main.cpp)
target_compile_features(example PRIVATE cxx_std_23)
target_compile_options(example PRIVATE -Wall -Werror -O2)
target_include_directories(example PRIVATE ../include)
target_include_directories(example SYSTEM PRIVATE ../vendor/vendor/include)
