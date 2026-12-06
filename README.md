[![Build Status](https://github.com/pqrs-org/cpp-signal-slot/workflows/CI/badge.svg)](https://github.com/pqrs-org/cpp-signal-slot/actions)
[![License](https://img.shields.io/badge/license-Boost%20Software%20License-blue.svg)](https://github.com/pqrs-org/cpp-signal-slot/blob/main/LICENSE.md)

# cpp-signal-slot

A header-only C++23 signal and slot library.

## Install

Copy the `include/pqrs` directory into your include directory.

## Example

Run the [example](example/main.cpp) to see explicit and scoped disconnection.

```shell
make -C example run
```

## Tests

```shell
make -C tests
```

## Refreshing vendored dependencies

Run the following command from the repository root.

```shell
make -C vendor update
```
