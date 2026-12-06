// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include "connection_test.hpp"
#include "delivery_test.hpp"

int main() {
  pqrs::signal_slot::test::run_connection_test();
  pqrs::signal_slot::test::run_delivery_test();
}
