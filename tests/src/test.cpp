// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include "connection_test.hpp"
#include "delivery_test.hpp"
#include <csignal>
#include <cstdlib>
#include <latch>
#include <memory>
#include <optional>
#include <pqrs/signal_slot.hpp>
#include <string_view>
#include <thread>

namespace {
[[noreturn]] void expect_abort(auto operation) {
  if (std::signal(SIGABRT, [](int) {
        std::_Exit(EXIT_SUCCESS);
      }) != SIG_ERR) {
    operation();
  }
  std::_Exit(EXIT_FAILURE);
}
} // namespace

int main(int argc, char* argv[]) {
  if (argc == 2) {
    namespace signal_slot = pqrs::signal_slot;

    if (std::string_view(argv[1]) == "--scoped-connection-self-destruction") {
      signal_slot::signal<void()> changed;
      std::optional<signal_slot::scoped_connection> scoped;
      scoped.emplace(changed.connect([&] {
        expect_abort([&] {
          scoped.reset();
        });
      }));
      changed();
    }

    if (std::string_view(argv[1]) == "--scoped-connection-capture-self-reset") {
      signal_slot::signal<void()> changed;
      signal_slot::scoped_connection subscription;
      auto capture = std::shared_ptr<void>(nullptr, [&](void*) {
        subscription.reset();
      });
      subscription = changed.connect([capture] {});
      capture.reset();
      expect_abort([&] {
        changed.unsafe_disconnect_all_slots();
      });
    }

    if (std::string_view(argv[1]) == "--scoped-connection-nested-reset") {
      signal_slot::signal<void()> changed;
      signal_slot::scoped_connection subscription;
      auto capture = std::shared_ptr<void>(nullptr, [&](void*) {
        subscription.reset();
      });
      subscription = changed.connect([capture] {});
      capture.reset();
      expect_abort([&] {
        subscription.reset();
      });
    }

    if (std::string_view(argv[1]) == "--scoped-connections-nested-reset") {
      signal_slot::signal<void()> changed;
      signal_slot::scoped_connections subscriptions;
      auto capture = std::shared_ptr<void>(nullptr, [&](void*) {
        subscriptions.reset();
      });
      subscriptions.add(changed.connect([capture] {}));
      capture.reset();
      expect_abort([&] {
        subscriptions.reset();
      });
    }

    if (std::string_view(argv[1]) == "--scoped-connections-self-reset") {
      signal_slot::signal<void()> first;
      signal_slot::signal<void()> second;
      std::latch entered{1};
      std::latch resume{1};
      signal_slot::scoped_connections subscriptions;
      subscriptions.add(first.connect([&] {
        entered.count_down();
        resume.wait();
      }));
      subscriptions.add(second.connect([&] {
        expect_abort([&] {
          subscriptions.reset();
        });
      }));

      std::jthread emitter([&] {
        first();
      });
      entered.wait();
      second();
      resume.count_down();
    }
    return EXIT_FAILURE;
  }

  pqrs::signal_slot::test::run_connection_test();
  pqrs::signal_slot::test::run_delivery_test();
}
