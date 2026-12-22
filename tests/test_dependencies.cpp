#include <doctest/doctest.h>
#include <pin/pin.hpp>

#include <concepts>
#include <string_view>
#include <vector>

namespace {

struct IWindow {
    virtual int width() const = 0;
};

struct IRenderer {
    virtual int draw() = 0;
};

static_assert(!std::copy_constructible<pin::Ref<IWindow>>);
static_assert(!std::move_constructible<pin::Ref<IWindow>>);
static_assert(!std::copy_constructible<pin::PreRef<IWindow>>);
static_assert(!std::move_constructible<pin::PreRef<IWindow>>);

TEST_CASE("only direct dependency fields are bound, including private fields") {
    struct Window final : pin::Provides<IWindow> {
        int width() const override { return 1280; }
    };
    struct Base {
        pin::Ref<IWindow> inherited;
    };
    struct Context {
        pin::Ref<IWindow> nested;
    };
    class Client : public Base {
        pin::Ref<const IWindow> window_;

      public:
        Context context;
        int width() const { return window_->width(); }
    };

    pin::Application app;
    auto &client = app.use<Client>();
    app.use<Window>();
    CHECK_THROWS_AS(client.width(), pin::Error);
    CHECK(app.run([&] {
        CHECK_THROWS_AS(client.inherited->width(), pin::Error);
        CHECK_THROWS_AS(client.context.nested->width(), pin::Error);
        return client.width();
    }) == 1280);
}

TEST_CASE("Ref allows mutual calls from start through the last stop") {
    struct Window final : pin::Provides<IWindow> {
        pin::Ref<IRenderer> renderer;
        int width() const override { return 640; }
        void initialize() { CHECK_THROWS_AS(renderer->draw(), pin::Error); }
        void start() { CHECK(renderer->draw() == 640); }
        void stop() noexcept { CHECK(renderer->draw() == 640); }
        void deinitialize() noexcept {
            CHECK_THROWS_AS(renderer->draw(), pin::Error);
        }
    };
    struct Renderer final : pin::Provides<IRenderer> {
        pin::Ref<IWindow> window;
        int draw() override { return window->width(); }
    };

    pin::Application app;
    auto &window = app.use<Window>();
    app.use<Renderer>();
    CHECK(app.run([&] { return window.renderer->draw(); }) == 640);
}

TEST_CASE("missing providers and PreRef cycles fail before initialization") {
    struct Observer {
        explicit Observer(bool &called) : called_(called) {}
        bool &called_;
        void initialize() { called_ = true; }
    };
    struct Window final : pin::Provides<IWindow> {
        pin::PreRef<IRenderer> renderer;
        int width() const override { return 640; }
    };
    struct Renderer final : pin::Provides<IRenderer> {
        pin::PreRef<IWindow> window;
        int draw() override { return window->width(); }
    };
    struct Client {
        pin::Ref<IWindow> window;
    };

    bool called = false;
    pin::Application app;
    app.use<Observer>(called);
    SUBCASE("missing PreRef provider") { app.use<Renderer>(); }
    SUBCASE("missing Ref provider") { app.use<Client>(); }
    SUBCASE("PreRef cycle") {
        app.use<Window>();
        app.use<Renderer>();
    }
    CHECK_THROWS_AS(app.run([&] {
        called = true;
        return 0;
    }),
                    pin::ConfigError);
    CHECK_FALSE(called);
    CHECK_THROWS_AS(app.run([] { return 0; }), pin::Error);
}

using Events = std::vector<std::string_view>;

struct ILogger {
    virtual void log(std::string_view event) = 0;
};

struct Logger final : pin::Provides<ILogger> {
    explicit Logger(Events &events) : events_(events) {}
    Events &events_;
    void log(std::string_view event) override { events_.push_back(event); }
    void initialize() { log("init logger"); }
    void start() { log("start logger"); }
    void stop() noexcept { log("stop logger"); }
    void deinitialize() noexcept { log("deinit logger"); }
};

enum class Failure { None, Initialize, Start, Entry };

class Client {
    pin::PreRef<ILogger> logger_;
    Failure failure_;

    void initialize() {
        log("init client");
        if (failure_ == Failure::Initialize) {
            throw failure_;
        }
    }
    void start() {
        log("start client");
        if (failure_ == Failure::Start) {
            throw failure_;
        }
    }
    void stop() noexcept { log("stop client"); }
    void deinitialize() noexcept { log("deinit client"); }

  public:
    explicit Client(Failure failure = Failure::None) : failure_(failure) {}
    void log(std::string_view event) { logger_->log(event); }
};

TEST_CASE(
    "PreRef orders startup and keeps the provider available through cleanup") {
    Events events;
    pin::Application app;
    auto &client = app.use<Client>();
    app.use<Logger>(events);
    CHECK_THROWS_AS(client.log("early"), pin::Error);
    CHECK(app.run([&] {
        client.log("entry");
        return 0;
    }) == 0);
    CHECK(events == Events{"init logger", "init client", "start logger",
                           "start client", "entry", "stop client",
                           "stop logger", "deinit client", "deinit logger"});
}

TEST_CASE("run propagates exceptions after unwinding only completed phases") {
    Events events;
    pin::Application app;
    Failure failure = Failure::None;
    Events expected;
    SUBCASE("initialize") {
        failure = Failure::Initialize;
        expected = {"init logger", "init client", "deinit logger"};
    }
    SUBCASE("start") {
        failure = Failure::Start;
        expected = {"init logger",  "init client", "start logger",
                    "start client", "stop logger", "deinit client",
                    "deinit logger"};
    }
    SUBCASE("entry") {
        failure = Failure::Entry;
        expected = {"init logger",  "init client",   "start logger",
                    "start client", "entry",         "stop client",
                    "stop logger",  "deinit client", "deinit logger"};
    }

    auto &client = app.use<Client>(failure);
    app.use<Logger>(events);
    try {
        app.run([&]() -> int {
            client.log("entry");
            throw Failure::Entry;
        });
        FAIL("expected an exception");
    } catch (Failure caught) {
        CHECK(caught == failure);
    }
    CHECK(events == expected);
    CHECK_THROWS_AS(app.run([] { return 0; }), pin::Error);
}

} // namespace
