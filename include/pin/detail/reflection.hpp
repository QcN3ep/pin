#pragma once

#include <algorithm>
#include <array>
#include <meta>
#include <string_view>
#include <type_traits>
#include <vector>

#include "../provides.hpp"
#include "../ref.hpp"

namespace pin::detail {

namespace meta = std::meta;

// Reflection is confined to declarations on the module itself.
consteval auto providedInterfaces(meta::info module) {
    std::vector<meta::info> result;
    for (auto base :
         meta::bases_of(module, meta::access_context::unchecked())) {
        auto type = meta::dealias(meta::type_of(base));
        if (meta::has_template_arguments(type) &&
            meta::template_of(type) == ^^Provides) {
            for (auto iface : meta::template_arguments_of(type)) {
                result.push_back(meta::dealias(iface));
            }
        }
    }
    return result;
}

consteval auto dependencyFields(meta::info module) {
    std::vector<meta::info> result;
    for (auto field : meta::nonstatic_data_members_of(
             module, meta::access_context::unchecked())) {
        auto type = meta::dealias(meta::type_of(field));
        if (meta::has_template_arguments(type) &&
            meta::template_of(type) == ^^Reference) {
            result.push_back(field);
        }
    }
    return result;
}

template <typename M, bool NoThrow> struct Callback {
    using Method = void (M::*)() noexcept(NoThrow);
    Method method_ = nullptr;
    bool valid_ = true;

    void operator()(M &module) const noexcept(NoThrow) {
        if (method_) {
            (module.*method_)();
        }
    }
};

// A missing hook is optional. A name with no matching overload is a mistake.
template <typename M, bool NoThrow>
consteval Callback<M, NoThrow> findCallback(std::string_view name) {
    using Method = typename Callback<M, NoThrow>::Method;
    using Plain = void();
    using Nothrow = void() noexcept;
    bool foundName = false;
    for (auto member :
         meta::members_of(^^M, meta::access_context::unchecked())) {
        if ((!meta::is_function(member) &&
             !meta::is_function_template(member)) ||
            !meta::has_identifier(member) ||
            meta::identifier_of(member) != name) {
            continue;
        }
        foundName = true;
        if (meta::is_function_template(member) ||
            meta::is_static_member(member) || meta::is_deleted(member)) {
            continue;
        }
        auto type = meta::type_of(member);
        if (meta::is_same_type(type, ^^Nothrow) ||
            (!NoThrow && meta::is_same_type(type, ^^Plain))) {
            return {meta::extract<Method>(member)};
        }
    }
    return {nullptr, !foundName};
}

// Work around GCC PR c++/127002. std::define_static_array can conflate
// members of same-named local classes in different functions. A separate
// std::array per ModuleInfo specialization keeps their reflections distinct.
template <typename M, auto Discover> consteval auto collectDeclarations() {
    std::array<meta::info, Discover(^^M).size()> result{};
    std::ranges::copy(Discover(^^M), result.begin());
    return result;
}

template <typename M> struct ModuleInfo {
    static_assert(std::is_nothrow_destructible_v<M>,
                  "pin: module destruction must be noexcept");

    static constexpr auto interfaces =
        collectDeclarations<M, providedInterfaces>();
    static constexpr auto dependencies =
        collectDeclarations<M, dependencyFields>();

    template <typename Visitor>
    static void forEachInterface(M &module, Visitor &&visit) {
        template for (constexpr auto iface : interfaces) {
            using I = [:iface:];
            static_assert(std::is_convertible_v<M *, I *>,
                          "pin: inherit Provides publicly and unambiguously");
            visit(static_cast<I &>(module));
        }
    }

    template <typename Visitor>
    static void forEachDependency(M &module, Visitor &&visit) {
        template for (constexpr auto field : dependencies) {
            static_assert(!meta::is_const_type(meta::type_of(field)) &&
                              !meta::is_volatile_type(meta::type_of(field)),
                          "pin: dependency fields must be writable");
            visit(module.[:field:]);
        }
    }

    static constexpr auto initialize = findCallback<M, false>("initialize");
    static constexpr auto start = findCallback<M, false>("start");
    static constexpr auto stop = findCallback<M, true>("stop");
    static constexpr auto deinitialize = findCallback<M, true>("deinitialize");

    static_assert(initialize.valid_, "pin: expected void initialize()");
    static_assert(start.valid_, "pin: expected void start()");
    static_assert(stop.valid_, "pin: expected void stop() noexcept");
    static_assert(deinitialize.valid_,
                  "pin: expected void deinitialize() noexcept");
};

} // namespace pin::detail
