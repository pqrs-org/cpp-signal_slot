// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <iostream>
#include <pqrs/signal_slot.hpp>
#include <sstream>

namespace {
class settings final {
public:
  pqrs::signal_slot::signal<void(int)> value_changed;
  pqrs::signal_slot::signal<void(int)> limit_changed;

  void set_value(int value) {
    if (value_ != value) {
      value_ = value;
      value_changed(value_);
    }
  }

  void set_limit(int limit) {
    if (limit_ != limit) {
      limit_ = limit;
      limit_changed(limit_);
    }
  }

private:
  int value_{0};
  int limit_{0};
};

class buffered_logger final {
public:
  explicit buffered_logger(settings& source)
      : value_subscription_(source.value_changed.connect([&buffer = values_](int value) {
          buffer << "Buffered value: " << value << '\n';
        })),
        limit_subscription_(source.limit_changed.connect([&buffer = limits_](int limit) {
          buffer << "Buffered limit: " << limit << '\n';
        })) {
  }

  ~buffered_logger() {
    value_subscription_.reset();
    limit_subscription_.reset();
    std::cout << values_.view() << limits_.view();
  }

private:
  std::ostringstream values_;
  std::ostringstream limits_;
  pqrs::signal_slot::scoped_connection value_subscription_;
  pqrs::signal_slot::scoped_connection limit_subscription_;
};
} // namespace

int main() {
  settings config;

  pqrs::signal_slot::scoped_connection log = config.value_changed.connect([](int value) {
    std::cout << "Value changed to " << value << '\n';
  });

  {
    pqrs::signal_slot::scoped_connection temporary = config.value_changed.connect([](int value) {
      std::cout << "Temporary subscriber received " << value << '\n';
    });

    config.set_value(10);
  }

  config.set_value(20);

  log.reset();
  config.set_value(30);

  {
    buffered_logger buffered_log(config);
    config.set_value(40);
    config.set_limit(100);
  }
}
