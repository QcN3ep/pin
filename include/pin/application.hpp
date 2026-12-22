#pragma once

#include <algorithm>
#include <cstddef>
#include <format>
#include <functional>
#include <memory>
#include <meta>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "detail/dependency_graph.hpp"
#include "detail/reflection.hpp"
#include "errors.hpp"
#include "type_id.hpp"

namespace pin {

class Application {
  public:
    Application() = default;
    Application(const Application &) = delete;
    Application &operator=(const Application &) = delete;

    // Each module lives in its own allocation so appending more modules never
    // invalidates a returned reference or an interface subobject address.
    template <typename M, typename... Args>
        requires(std::is_class_v<M> && std::is_same_v<M, std::remove_cv_t<M>>)
    M &use(Args &&...args) & {
        using Info = detail::ModuleInfo<M>;
        if (state_ == State::Constructing) {
            throw ConfigError(
                "pin: cannot add modules from a module constructor");
        }
        if (state_ == State::Frozen) {
            throw ConfigError("pin: cannot add modules after run begins");
        }
        checkRegistration<M>();

        const auto first = interfaces_.size();
        state_ = State::Constructing;
        try {
            auto module = std::make_unique<M>(std::forward<Args>(args)...);
            M &instance = *module;
            Info::forEachInterface(instance, [&]<typename I>(I &iface) {
                interfaces_.push_back(
                    {typeId<I>(), modules_.size(), std::addressof(iface)});
            });
            modules_.push_back(makeEntry(std::move(module)));
            state_ = State::Assembling;
            return instance;
        } catch (...) {
            interfaces_.resize(first);
            state_ = State::Assembling;
            throw;
        }
    }

    template <typename F>
        requires std::is_invocable_r_v<int, F &>
    int run(F &&entry) & {
        if (state_ == State::Constructing) {
            throw ConfigError("pin: cannot run from a module constructor");
        }
        if (state_ == State::Frozen) {
            throw Error("pin: Application::run() can only be called once");
        }
        state_ = State::Frozen;
        Execution execution(std::move(modules_), std::move(interfaces_));
        execution.start();
        return std::invoke(entry);
    }

  private:
    enum class State { Assembling, Constructing, Frozen };
    using InterfaceEntry = detail::InterfaceEntry;
    using Providers = std::span<const InterfaceEntry>;

    struct ModuleEntry {
        TypeId id_;
        std::string_view name_;
        std::unique_ptr<void, void (*)(void *) noexcept> object_;
        void (*collect_)(void *, detail::DependencyGraph &, Providers);
        void (*initialize_)(void *);
        void (*start_)(void *);
        void (*stop_)(void *) noexcept;
        void (*deinitialize_)(void *) noexcept;
    };

    template <typename M>
    static ModuleEntry makeEntry(std::unique_ptr<M> module) noexcept {
        using Info = detail::ModuleInfo<M>;
        return {
            typeId<M>(),
            std::meta::display_string_of(^^M),
            {module.release(),
             [](void *ptr) noexcept {
                 std::default_delete<M>{}(static_cast<M *>(ptr));
             }},
            [](void *ptr, detail::DependencyGraph &graph, Providers providers) {
                graph.add(*static_cast<M *>(ptr), providers);
            },
            [](void *ptr) { Info::initialize(*static_cast<M *>(ptr)); },
            [](void *ptr) { Info::start(*static_cast<M *>(ptr)); },
            [](void *ptr) noexcept { Info::stop(*static_cast<M *>(ptr)); },
            [](void *ptr) noexcept {
                Info::deinitialize(*static_cast<M *>(ptr));
            },
        };
    }

    // The execution owns all modules, including when validation or startup
    // throws. Only completed phases are unwound, in reverse dependency order.
    class Execution {
      public:
        Execution(std::vector<ModuleEntry> modules,
                  std::vector<InterfaceEntry> interfaces)
            : modules_(std::move(modules)), graph_(modules_.size()) {
            std::ranges::sort(interfaces, {}, &InterfaceEntry::id_);
            for (auto &module : modules_) {
                module.collect_(module.object_.get(), graph_, interfaces);
            }
            order_ = graph_.initializationOrder();
        }

        void start() {
            for (auto i : order_) {
                auto &module = modules_[i];
                graph_.setPreRefs(i, true);
                module.initialize_(module.object_.get());
                ++initialized_;
            }
            graph_.setRefs(true);
            for (auto i : order_) {
                auto &module = modules_[i];
                module.start_(module.object_.get());
                ++started_;
            }
        }

        ~Execution() {
            while (started_ > 0) {
                auto &module = modules_[order_[--started_]];
                module.stop_(module.object_.get());
            }
            if (initialized_ == order_.size()) {
                graph_.setRefs(false);
            } else {
                // The failing initializer had access to its PreRefs but did
                // not finish, so it gets no deinitialize callback.
                graph_.setPreRefs(order_[initialized_], false);
            }
            while (initialized_ > 0) {
                const auto i = order_[--initialized_];
                auto &module = modules_[i];
                module.deinitialize_(module.object_.get());
                graph_.setPreRefs(i, false);
            }
        }

      private:
        std::vector<ModuleEntry> modules_;
        detail::DependencyGraph graph_;
        std::vector<std::size_t> order_;
        std::size_t initialized_ = 0;
        std::size_t started_ = 0;
    };

    template <typename M> void checkRegistration() const {
        constexpr auto name = std::meta::display_string_of(^^M);
        if (std::ranges::contains(modules_, typeId<M>(), &ModuleEntry::id_)) {
            throw ConfigError(
                std::format("pin: module '{}' was added twice", name));
        }
        template for (constexpr auto iface :
                      detail::ModuleInfo<M>::interfaces) {
            using I = [:iface:];
            auto it = std::ranges::find(interfaces_, typeId<I>(),
                                        &InterfaceEntry::id_);
            if (it != interfaces_.end()) {
                throw ConfigError(std::format(
                    "pin: interface '{}' is provided by both '{}' and '{}'",
                    std::meta::display_string_of(iface),
                    modules_[it->owner_].name_, name));
            }
        }
    }

    std::vector<ModuleEntry> modules_;
    std::vector<InterfaceEntry> interfaces_;
    State state_ = State::Assembling;
};

} // namespace pin
