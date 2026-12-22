#pragma once

#include <algorithm>
#include <cstddef>
#include <format>
#include <memory>
#include <meta>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "../errors.hpp"
#include "reflection.hpp"

namespace pin::detail {

// Each type has one address across translation units. The ranges algorithms
// use std::ranges::less to give unrelated pointers a strict total order.
struct TypeTag {};
template <typename T> inline constexpr TypeTag typeTag{};

struct InterfaceEntry {
    const TypeTag *id_;
    std::size_t owner_;
    void *address_;
};

// Defer binding so validation failures leave every field unbound.
class DependencyGraph {
  public:
    explicit DependencyGraph(std::size_t moduleCount) {
        nodes_.reserve(moduleCount);
    }

    template <typename M>
    void add(M &module, std::span<const InterfaceEntry> providers) {
        constexpr auto name = std::meta::display_string_of(^^M);
        nodes_.push_back({name, early_.size(), 0});
        ModuleInfo<M>::forEachDependency(module, [&]<typename R>(R &field) {
            using I = typename R::Interface;
            const auto *id = &typeTag<std::remove_cv_t<I>>;
            auto provider = std::ranges::lower_bound(providers, id, {},
                                                     &InterfaceEntry::id_);
            if (provider == providers.end() || provider->id_ != id) {
                throw ConfigError(
                    std::format("pin: module '{}' requires {}<{}> but no "
                                "provider was registered",
                                name, R::early ? "PreRef" : "Ref",
                                std::meta::display_string_of(^^I)));
            }
            Binding binding{std::addressof(field), provider->address_,
                            [](void *ref, void *address) noexcept {
                                RefAccess::bind(*static_cast<R *>(ref),
                                                static_cast<I *>(address));
                            }};
            if constexpr (R::early) {
                early_.push_back({binding, provider->owner_});
                ++nodes_.back().count_;
            } else {
                regular_.push_back(binding);
            }
        });
    }

    [[nodiscard]] std::vector<std::size_t> initializationOrder() const {
        enum class State { Unseen, Active, Done };
        struct Frame {
            std::size_t module_;
            std::size_t next_;
        };
        std::vector<State> states(nodes_.size(), State::Unseen);
        // Keep the active path so cycle reports exclude unrelated consumers.
        std::vector<Frame> path;
        std::vector<std::size_t> order;
        order.reserve(nodes_.size());
        for (std::size_t i = 0; i < nodes_.size(); ++i) {
            if (states[i] == State::Done) {
                continue;
            }
            states[i] = State::Active;
            path.push_back({i, 0});
            while (!path.empty()) {
                auto &frame = path.back();
                const auto deps = prerequisites(frame.module_);
                if (frame.next_ == deps.size()) {
                    states[frame.module_] = State::Done;
                    order.push_back(frame.module_);
                    path.pop_back();
                    continue;
                }
                const auto provider = deps[frame.next_++].owner_;
                if (states[provider] == State::Active) {
                    std::string message = "pin: PreRef dependency cycle: ";
                    auto first =
                        std::ranges::find(path, provider, &Frame::module_);
                    for (auto it = first; it != path.end(); ++it) {
                        message += nodes_[it->module_].name_;
                        message += " -> ";
                    }
                    message += nodes_[provider].name_;
                    throw ConfigError(message);
                }
                if (states[provider] == State::Unseen) {
                    states[provider] = State::Active;
                    path.push_back({provider, 0});
                }
            }
        }
        return order;
    }

    void setPreRefs(std::size_t module, bool available) const noexcept {
        for (const auto &dep : prerequisites(module)) {
            dep.binding_.set(available);
        }
    }

    void setRefs(bool available) const noexcept {
        for (const auto &binding : regular_) {
            binding.set(available);
        }
    }

  private:
    struct Binding {
        void *field_;
        void *address_;
        void (*assign_)(void *, void *) noexcept;

        void set(bool available) const noexcept {
            assign_(field_, available ? address_ : nullptr);
        }
    };

    struct Prerequisite {
        Binding binding_;
        std::size_t owner_;
    };

    struct Node {
        std::string_view name_;
        std::size_t first_;
        std::size_t count_;
    };

    [[nodiscard]] std::span<const Prerequisite>
    prerequisites(std::size_t module) const noexcept {
        const auto &node = nodes_[module];
        return std::span(early_).subspan(node.first_, node.count_);
    }

    std::vector<Node> nodes_;
    std::vector<Prerequisite> early_;
    std::vector<Binding> regular_;
};

} // namespace pin::detail
