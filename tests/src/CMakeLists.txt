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
add_test(
  NAME signal_slot_scoped_connection_self_destruction_test
  COMMAND signal_slot_test --scoped-connection-self-destruction
)
add_test(
  NAME signal_slot_scoped_connection_capture_self_reset_test
  COMMAND signal_slot_test --scoped-connection-capture-self-reset
)
add_test(
  NAME signal_slot_scoped_connections_self_reset_test
  COMMAND signal_slot_test --scoped-connections-self-reset
)
add_test(
  NAME signal_slot_scoped_connection_nested_reset_test
  COMMAND signal_slot_test --scoped-connection-nested-reset
)
add_test(
  NAME signal_slot_scoped_connections_nested_reset_test
  COMMAND signal_slot_test --scoped-connections-nested-reset
)
set_tests_properties(
  signal_slot_test
  signal_slot_scoped_connection_self_destruction_test
  signal_slot_scoped_connection_capture_self_reset_test
  signal_slot_scoped_connections_self_reset_test
  signal_slot_scoped_connection_nested_reset_test
  signal_slot_scoped_connections_nested_reset_test
  PROPERTIES TIMEOUT 10
)

add_test(
  NAME signal_slot_cmake_consumer_test
  COMMAND "${CMAKE_CTEST_COMMAND}"
          --build-and-test "${CMAKE_CURRENT_SOURCE_DIR}/cmake_consumer"
                           "${CMAKE_CURRENT_BINARY_DIR}/cmake_consumer"
          --build-generator "${CMAKE_GENERATOR}"
          --build-options "-DSIGNAL_SLOT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/../.."
                          -DBUILD_TESTING=ON
          --test-command consumer
)
