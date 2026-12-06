cmake_minimum_required(VERSION 3.24)
project(pqrs_signal_slot_tests LANGUAGES CXX)

enable_testing()
find_package(Threads REQUIRED)

add_executable(signal_slot_test test.cpp)
target_compile_features(signal_slot_test PRIVATE cxx_std_23)
target_include_directories(signal_slot_test PRIVATE ../../include)
target_include_directories(signal_slot_test SYSTEM PRIVATE ../../vendor/vendor/include)
target_link_libraries(signal_slot_test PRIVATE Threads::Threads)
add_test(NAME signal_slot_test COMMAND signal_slot_test)
set_tests_properties(signal_slot_test PROPERTIES TIMEOUT 10)
