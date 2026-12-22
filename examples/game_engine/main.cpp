#include <pin/pin.hpp>

#include <cstdio>
#include <exception>
#include <print>
#include <string_view>

namespace {

struct ILogger {
    virtual ~ILogger() = default;
    virtual void info(std::string_view message) = 0;
};

struct Size {
    int width;
    int height;
};

struct IWindow {
    virtual ~IWindow() = default;
    [[nodiscard]] virtual Size size() const = 0;
    virtual void pollEvents() = 0;
    [[nodiscard]] virtual bool shouldClose() const = 0;
};

struct IRenderer {
    virtual ~IRenderer() = default;
    virtual void onResize() = 0;
    virtual void draw() = 0;
};

class Logger final : public pin::Provides<ILogger> {
  public:
    void info(std::string_view message) override {
        std::println("[game] {}", message);
    }
};

class Window final : public pin::Provides<IWindow> {
    pin::PreRef<ILogger> logger_;
    pin::Ref<IRenderer> renderer_;
    Size size_;
    int frame_ = 0;

    void initialize() { logger_->info("window initialized"); }

  public:
    explicit Window(Size size) : size_(size) {}

    [[nodiscard]] Size size() const override { return size_; }
    [[nodiscard]] bool shouldClose() const override { return frame_ >= 3; }

    void pollEvents() override {
        // Simulate a window resize on the second frame.
        if (++frame_ == 2) {
            size_ = {1920, 1080};
            renderer_->onResize();
        }
    }
};

class Renderer final : public pin::Provides<IRenderer> {
    pin::PreRef<ILogger> logger_;
    pin::Ref<const IWindow> window_;

    void initialize() { logger_->info("renderer initialized"); }
    void start() { onResize(); }

  public:
    void onResize() override {
        auto [width, height] = window_->size();
        std::println("set viewport to {}x{}", width, height);
    }

    void draw() override { std::println("draw frame"); }
};

class Game {
    pin::Ref<IWindow> window_;
    pin::Ref<IRenderer> renderer_;

  public:
    int run() {
        while (!window_->shouldClose()) {
            window_->pollEvents();
            renderer_->draw();
        }
        return 0;
    }
};

} // namespace

int main() {
    try {
        pin::Application app;
        auto &game = app.use<Game>();
        app.use<Renderer>();
        app.use<Window>(Size{1280, 720});
        app.use<Logger>();
        return app.run([&game] { return game.run(); });
    } catch (const std::exception &error) {
        std::println(stderr, "{}", error.what());
        return 1;
    }
}
