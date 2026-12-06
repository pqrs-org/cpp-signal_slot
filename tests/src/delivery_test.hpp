#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <boost/ut.hpp>
#include <cstdlib>
#include <memory>
#include <pqrs/signal_slot.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace pqrs::signal_slot::test {
inline void run_delivery_test() {
  using namespace boost::ut;
  using namespace boost::ut::literals;

  "changes to subscriptions during delivery"_test = [] {
    signal<void(int)> changed;
    connection later;
    std::vector<int> calls;

    changed.connect([&](int value) {
      calls.push_back(value);
      later.disconnect();
      if (value == 1) {
        changed.connect([&](int next) { calls.push_back(next * 10); });
      }
    });
    later = changed.connect([&](int) { std::abort(); });

    expect(changed(1) == 1);
    expect(!later.connected());
    expect(changed(2) == 2);
    expect(calls == std::vector{1, 2, 20});
  };

  "mutable and move only handlers"_test = [] {
    signal<void(std::string, int&)> changed;
    std::vector<std::string> messages;
    changed.connect([counter = std::make_unique<int>(0), &messages](std::string message, int& count) {
      count += ++*counter;
      messages.push_back(std::move(message));
    });
    changed.connect([count = 0, &messages](std::string message, int& total) mutable {
      total += ++count;
      messages.push_back(std::move(message));
    });

    int total = 0;
    expect(changed("first", total) == 2);
    expect(changed("second", total) == 2);
    expect(total == 6);
    expect(messages == std::vector<std::string>{"first", "first", "second", "second"});
  };

  "value arguments are copied for the emission and each invoked slot"_test = [] {
    struct argument final {
      explicit argument(unsigned int& copies)
          : copies(copies) {
      }

      argument(const argument& other)
          : copies(other.copies) {
        ++copies;
      }

      argument(argument&&) = default;

      unsigned int& copies;
    };

    unsigned int copies = 0;
    const argument value(copies);
    signal<void(argument)> changed;

    expect(changed(value) == 0);
    expect(copies == 1);

    changed.connect([](argument) {});
    copies = 0;
    expect(changed(value) == 1);
    expect(copies == 2);

    changed.connect([](argument) {});
    copies = 0;
    expect(changed(value) == 2);
    expect(copies == 3);

    copies = 0;
    expect(changed(argument(copies)) == 2);
    expect(copies == 2);
  };

  "delivery keeps value arguments alive after the source is destroyed"_test = [] {
    signal<void(std::string)> changed;
    const std::string expected(128, 'x');
    auto source = std::make_unique<std::string>(expected);
    std::string received;

    changed.connect([&](const std::string&) { source.reset(); });
    changed.connect([&](std::string value) { received = std::move(value); });

    expect(changed(*source) == 2);
    expect(!source);
    expect(received == expected);
  };

  "recursive delivery and disconnection"_test = [] {
    signal<void(int)> changed;
    std::vector<int> calls;
    auto first = changed.connect([&](int value) {
      calls.push_back(value);
      if (value == 1) {
        expect(changed(2) == 2);
        changed.disconnect_all_slots();
      }
    });
    changed.connect([&](int value) { calls.push_back(value * 10); });
    expect(changed(1) == 1);
    expect(calls == std::vector{1, 2, 20});
    expect(!first.connected());
    expect(changed.empty());
  };

  "publisher can be destroyed by a callback"_test = [] {
    auto changed = std::make_unique<signal<void()>>();
    auto first = changed->connect([&] { changed.reset(); });
    auto later = changed->connect([] { std::abort(); });
    expect((*changed)() == 1);
    expect(!first.connected());
    expect(!later.connected());
  };

  "callback exceptions propagate"_test = [] {
    signal<void()> changed;
    auto throwing = changed.connect([] { throw std::runtime_error("handler error"); });
    unsigned int calls = 0;
    changed.connect([&] { ++calls; });
    expect(throws<std::runtime_error>([&] { changed(); }));
    expect(calls == 0);
    throwing.disconnect();
    expect(changed() == 1);
    expect(calls == 1);
  };
}
} // namespace pqrs::signal_slot::test
