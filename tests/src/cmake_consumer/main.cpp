// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <pqrs/signal_slot.hpp>

int main() {
  pqrs::signal_slot::signal<void()> changed;
  auto subscription = changed.connect([] {});
  return changed() == 1 ? 0 : 1;
}
