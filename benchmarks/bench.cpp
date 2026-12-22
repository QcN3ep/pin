#include <benchmark/benchmark.h>
#include <cstddef>
#include <pin/pin.hpp>
#include <ranges>
#include <type_traits>

namespace pin_bench {

struct ICounter {
    virtual ~ICounter() = default;
    [[nodiscard]] virtual int value() const = 0;
};

class Counter final : public pin::Provides<ICounter> {
    int value_ = 42;

  public:
    [[nodiscard, gnu::noinline]] int value() const override { return value_; }
};

struct Client {
    pin::Ref<ICounter> counter;
};

void bmApplicationLifecycle(benchmark::State &state) {
    for (auto _ : state) {
        pin::Application app;
        auto &client = app.use<Client>();
        app.use<Counter>();
        benchmark::DoNotOptimize(
            app.run([&client] { return client.counter->value(); }));
    }
}
BENCHMARK(bmApplicationLifecycle);

template <int I> struct ILink {};

template <int I> struct Link : pin::Provides<ILink<I>> {
    std::conditional_t<I == 0, std::nullptr_t, pin::PreRef<ILink<I - 1>>>
        previous;

    void initialize() {}
    void start() {}
    void stop() noexcept {}
    void deinitialize() noexcept {}
};

template <int N> void bmLifecycleScaling(benchmark::State &state) {
    for (auto _ : state) {
        pin::Application app;
        template for (constexpr int i : std::views::iota(0, N)) {
            app.use<Link<N - 1 - i>>();
        }
        benchmark::DoNotOptimize(app.run([] { return 0; }));
    }
    state.SetItemsProcessed(state.iterations() * N);
}
BENCHMARK_TEMPLATE(bmLifecycleScaling, 1);
BENCHMARK_TEMPLATE(bmLifecycleScaling, 8);
BENCHMARK_TEMPLATE(bmLifecycleScaling, 32);
BENCHMARK_TEMPLATE(bmLifecycleScaling, 128);

template <typename Handle>
void measureCalls(benchmark::State &state, Handle &counter) {
    for (auto _ : state) {
        // Keep the dynamic target opaque in both versions of the call.
        benchmark::DoNotOptimize(counter);
        benchmark::DoNotOptimize(counter->value());
    }
}

void bmRefInterfaceCall(benchmark::State &state) {
    pin::Application app;
    auto &client = app.use<Client>();
    app.use<Counter>();
    app.run([&] {
        measureCalls(state, client.counter);
        return 0;
    });
}
BENCHMARK(bmRefInterfaceCall);

void bmRawInterfaceCall(benchmark::State &state) {
    Counter counter;
    ICounter *interface = &counter;
    measureCalls(state, interface);
}
BENCHMARK(bmRawInterfaceCall);

} // namespace pin_bench
