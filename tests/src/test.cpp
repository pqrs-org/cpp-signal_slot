// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include "connection_test.hpp"
#include "delivery_test.hpp"
#include <csignal>
#include <cstdlib>
#include <optional>
#include <string_view>

int main(int argc, char* argv[]) {
  if (argc == 2 && std::string_view(argv[1]) == "--scoped-connection-self-destruction") {
    pqrs::signal_slot::signal<void()> changed;
    std::optional<pqrs::signal_slot::scoped_connection> scoped;
    scoped.emplace(changed.connect([&] { scoped.reset(); }));

    if (std::signal(SIGABRT, [](int) { std::_Exit(EXIT_SUCCESS); }) == SIG_ERR) {
      return EXIT_FAILURE;
    }
    changed();
    return EXIT_FAILURE;
  }

  pqrs::signal_slot::test::run_connection_test();
  pqrs::signal_slot::test::run_delivery_test();
}
