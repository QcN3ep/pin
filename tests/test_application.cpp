#include <doctest/doctest.h>
#include <pin/pin.hpp>

#include <functional>
#include <memory>
#include <stdexcept>
#include <utility>

namespace {

struct ILogger {};
struct IWindow {};
struct Logger : pin::Provides<ILogger> {};
struct Window : pin::Provides<IWindow> {};

TEST_CASE(
    "use constructs immediately and keeps the module alive through entry") {
    struct Module {
        Module(std::unique_ptr<int> value, bool &destroyed)
            : value_(std::move(value)), destroyed_(destroyed) {}
        ~Module() { destroyed_ = true; }

        std::unique_ptr<int> value_;
        bool &destroyed_;
    };

    bool destroyed = false;
    pin::Application app;
    auto &module = app.use<Module>(std::make_unique<int>(42), destroyed);
    CHECK(*module.value_ == 42);
    app.use<Logger>();
    CHECK(app.run([&] { return *module.value_; }) == 42);
    CHECK(destroyed);
}

TEST_CASE("use rejects duplicate modules and providers before construction") {
    struct Module {
        explicit Module(int &count) { ++count; }
    };
    struct Services : pin::Provides<IWindow, ILogger> {
        explicit Services(int &count) { ++count; }
    };

    int count = 0;
    pin::Application app;
    app.use<Module>(count);
    CHECK_THROWS_AS(app.use<Module>(count), pin::ConfigError);
    app.use<Logger>();
    CHECK_THROWS_AS(app.use<Services>(count), pin::ConfigError);
    CHECK(count == 1);
    CHECK_NOTHROW(app.use<Window>());
}

TEST_CASE("failed construction leaves the application open for assembly") {
    struct Service : pin::Provides<ILogger> {
        explicit Service(bool fail) {
            if (fail) {
                throw std::logic_error("construction failed");
            }
        }
    };

    pin::Application app;
    app.use<Window>();
    CHECK_THROWS_WITH_AS(app.use<Service>(true), "construction failed",
                         std::logic_error);
    CHECK_NOTHROW(app.use<Service>(false));
    CHECK_THROWS_AS(app.use<Window>(), pin::ConfigError);
    CHECK(app.run([] { return 0; }) == 0);
}

TEST_CASE("constructors cannot reenter use or run") {
    struct Module {
        explicit Module(pin::Application &app) {
            CHECK_THROWS_AS(app.use<Logger>(), pin::ConfigError);
            CHECK_THROWS_AS(app.run([] { return 0; }), pin::ConfigError);
        }
    };

    pin::Application app;
    app.use<Module>(app);
    app.use<Logger>();
    CHECK(app.run([] { return 0; }) == 0);
}

TEST_CASE("run freezes registration and invokes the entry only once even "
          "without modules") {
    pin::Application app;
    int calls = 0;
    std::function<int()> entry = [&] {
        ++calls;
        CHECK_THROWS_AS(app.use<Logger>(), pin::ConfigError);
        CHECK_THROWS_AS(app.run([] { return 0; }), pin::Error);
        return -7;
    };

    CHECK(app.run(entry) == -7);
    CHECK_THROWS_AS(app.use<Logger>(), pin::ConfigError);
    CHECK_THROWS_AS(app.run(entry), pin::Error);
    CHECK(calls == 1);
}

} // namespace
