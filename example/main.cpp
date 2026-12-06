// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <iostream>
#include <pqrs/signal_slot.hpp>

int main() {
  pqrs::signal_slot::signal<void(int)> value_changed;

  auto log = value_changed.connect([](int value) {
    std::cout << "Value changed to " << value << '\n';
  });

  {
    pqrs::signal_slot::scoped_connection temporary = value_changed.connect([](int value) {
      std::cout << "Temporary subscriber received " << value << '\n';
    });

    value_changed(10);
  }

  value_changed(20);

  log.disconnect();
  std::cout << "Callbacks after disconnect: " << value_changed(30) << '\n';
}
