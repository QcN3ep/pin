#pragma once

#include <algorithm>
#include <cstddef>
#include <format>
#include <memory>
#include <meta>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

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
        if (constructing_) {
            throw ConfigError(
                "pin: cannot add modules from a module constructor");
        }
        checkRegistration<M>();

        const auto first = interfaces_.size();
        constructing_ = true;
        try {
            auto module = std::make_unique<M>(std::forward<Args>(args)...);
            M &instance = *module;
            Info::forEachInterface(instance, [&]<typename I>(I &iface) {
                interfaces_.push_back(
                    {typeId<I>(), modules_.size(), std::addressof(iface)});
            });
            modules_.push_back({
                typeId<M>(),
                std::meta::display_string_of(^^M),
                {module.release(),
                 [](void *ptr) noexcept {
                     std::default_delete<M>{}(static_cast<M *>(ptr));
                 }},
            });
            constructing_ = false;
            return instance;
        } catch (...) {
            interfaces_.resize(first);
            constructing_ = false;
            throw;
        }
    }

  private:
    struct ModuleEntry {
        TypeId id_;
        std::string_view name_;
        std::unique_ptr<void, void (*)(void *) noexcept> object_;
    };

    struct InterfaceEntry {
        TypeId id_;
        std::size_t owner_;
        void *address_;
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
    bool constructing_ = false;
};

} // namespace pin
