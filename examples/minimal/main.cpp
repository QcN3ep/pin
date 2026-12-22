#include <pin/pin.hpp>

#include <cstdio>

namespace {

struct ILogger {
    virtual ~ILogger() = default;
    virtual void info(const char *message) noexcept = 0;
};

class ConsoleLogger final : public pin::Provides<ILogger> {
  public:
    void info(const char *message) noexcept override { std::puts(message); }
};

class ApplicationModule {
    pin::PreRef<ILogger> logger_;

    void initialize() { logger_->info("module initialized"); }
    void start() { logger_->info("module started"); }
    void stop() noexcept { logger_->info("module stopped"); }
    void deinitialize() noexcept { logger_->info("module deinitialized"); }

  public:
    int run() {
        logger_->info("entry");
        return 0;
    }
};

} // namespace

int main() {
    pin::Application app;
    auto &module = app.use<ApplicationModule>();
    app.use<ConsoleLogger>();
    return app.run([&module] { return module.run(); });
}
