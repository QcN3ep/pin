# Pin

<p align="center">
  <a href="https://github.com/QcN3ep/pin/actions/workflows/ci.yml"><img src="https://github.com/QcN3ep/pin/actions/workflows/ci.yml/badge.svg" alt="CI"></a>
  <img src="https://img.shields.io/badge/C%2B%2B-26-00599C?logo=cplusplus&logoColor=white" alt="C++26">
  <img src="https://img.shields.io/badge/header--only-library-6A737D" alt="Header-only library">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MITNC--1.0-555" alt="MIT + NO CLAUDE License (MITNC-1.0)"></a>
</p>

Pin is a simple header-only C++26 framework for module dependencies and lifecycles.

## Quick start

Pin requires CMake 3.30 or newer and a compiler that supports C++26 static reflection and expansion statements. So far, it can work with GCC 16.2 and libstdc++.

Build the tests and examples:

```sh
cmake -S . -B build -DCMAKE_CXX_COMPILER=g++
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Use Pin from another CMake project with `add_subdirectory`:

```cmake
add_subdirectory(path/to/pin)
target_link_libraries(my_app PRIVATE pin::pin)
```

`FetchContent` works the same way:

```cmake
include(FetchContent)
FetchContent_Declare(pin
    GIT_REPOSITORY https://github.com/QcN3ep/pin.git
    GIT_TAG main)
FetchContent_MakeAvailable(pin)
target_link_libraries(my_app PRIVATE pin::pin)
```

After installing Pin, use its package configuration instead:

```cmake
find_package(pin CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE pin::pin)
```

The install is enabled by default when Pin is the top-level project. Set
`-DPIN_INSTALL=OFF` to disable it, or set `-DPIN_INSTALL=ON` when Pin is added
as a subdirectory.

Pin's public API consists of a few building blocks:

* `pin::Application` owns modules. Register each module with `use<M>(args...)`, which constructs it immediately and returns a stable reference.
* A module directly and publicly inherits from `pin::Provides<I...>` to provide one or more interfaces. Each interface can have one provider in an application.
* Add `pin::Ref<I>` or `pin::PreRef<I>` as direct module fields to declare dependencies. `Ref` is available after all modules initialize until all `stop()` callbacks finish. `PreRef` is available during the consumer's initialization and cleanup, and makes its provider initialize first.
* Optional `initialize()`, `start()`, `stop() noexcept`, and `deinitialize() noexcept` methods define module lifecycle work. `app.run(entry)` initializes and starts the modules, calls the no-argument entry that returns an `int`, then stops and deinitializes modules in reverse order.

Here is a small application with one provided interface and one consumer:

```cpp
#include <pin/pin.hpp>

struct IValue {
    virtual ~IValue() = default;
    virtual int get() const = 0;
};

class Value final : public pin::Provides<IValue> {
public:
    int get() const override { return 67676767; }
};

struct Client {
    pin::Ref<IValue> value;

    int run() const { return value->get() == 67676767 ? 0 : 1; }
};

int main() {
    pin::Application app;
    auto& client = app.use<Client>();
    app.use<Value>();
    return app.run([&client] { return client.run(); });
}
```

## License

Pin is distributed under the [MIT + NO CLAUDE License (MITNC-1.0)](LICENSE).
