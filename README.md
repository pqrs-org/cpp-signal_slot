[![Build Status](https://github.com/pqrs-org/cpp-signal_slot/workflows/CI/badge.svg)](https://github.com/pqrs-org/cpp-signal_slot/actions)
[![License](https://img.shields.io/badge/license-Boost%20Software%20License-blue.svg)](https://github.com/pqrs-org/cpp-signal_slot/blob/main/LICENSE.md)

# cpp-signal_slot

A header-only C++23 signal and slot library.

## Install

Copy the `include/pqrs` directory into your include directory. Also make the `pqrs/gsl.hpp` and `gsl/` headers available on your include path. Both are provided under `vendor/vendor/include`.

## Requirements

cpp-signal_slot depends on the following classes.

- [pqrs::gsl](https://github.com/pqrs-org/cpp-gsl)

## Refreshing vendored dependencies

Run the following command from the repository root.

```shell
make -C vendor update
```
