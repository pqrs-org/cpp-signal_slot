#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <boost/ut.hpp>
#include <cstddef>
#include <cstdlib>
#include <latch>
#include <memory>
#include <pqrs/signal_slot.hpp>
#include <thread>

namespace pqrs::signal_slot::test {
inline void run_connection_test() {
  using namespace boost::ut;
  using namespace boost::ut::literals;

  "connection lifetime"_test = [] {
    signal<void()> changed;
    unsigned int calls = 0;
    expect(changed.empty());
    changed.connect([&] { ++calls; });
    {
      scoped_connection scoped = changed.connect([&] { ++calls; });
      expect(scoped.connected());
      expect(changed() == 2);
      scoped = changed.connect([&] { calls += 10; });
      expect(changed() == 2);
      expect(calls == 13);
    }
    expect(changed() == 1);
    expect(calls == 14);

    auto explicit_connection = changed.connect([] {});
    changed.disconnect_all_slots();
    expect(!explicit_connection.connected());
    explicit_connection.disconnect();
    expect(changed.empty());
    expect(changed() == 0);
    explicit_connection = changed.connect([] {});
    expect(changed() == 1);
  };

  "destruction of captures can reenter subscription management"_test = [] {
    signal<void()> changed;
    auto capture = std::shared_ptr<void>(nullptr, [&](void*) {
      expect(changed.empty());
      changed.connect([] {});
    });
    auto subscription = changed.connect([capture] {});
    capture.reset();
    subscription.disconnect();
    expect(changed() == 1);

    auto owner = std::make_unique<signal<void()>>();
    auto* publisher = owner.get();
    auto late_capture = std::shared_ptr<void>(nullptr, [&](void*) {
      publisher->disconnect_all_slots();
      expect(!publisher->connect([] {}).connected());
    });
    owner->connect([late_capture] {});
    late_capture.reset();
    owner.reset();
  };

  "disconnection does not wait for running handler"_test = [] {
    signal<void()> changed;
    std::latch entered{1};
    std::latch release{1};
    auto first = changed.connect([&] {
      entered.count_down();
      release.wait();
    });
    auto later = changed.connect([] { std::abort(); });

    std::size_t invoked = 0;
    std::jthread worker([&] { invoked = changed(); });
    entered.wait();
    first.disconnect();
    later.disconnect();
    expect(changed.empty());
    release.count_down();
    worker.join();
    expect(invoked == 1);
  };
}
} // namespace pqrs::signal_slot::test
