#pragma once

#include <type_traits>

#include "errors.hpp"

namespace pin {
namespace detail {

template <typename I, bool Early> class Reference {
  public:
    using Interface = I;
    static constexpr bool early = Early;

    // Only the registered field gets unbound. A copy would go stale.
    Reference() = default;
    Reference(const Reference &) = delete;
    Reference &operator=(const Reference &) = delete;

    [[nodiscard]] I *operator->() const {
        if (!ptr_) {
            throw Error("pin: dependency accessed outside its available phase");
        }
        return ptr_;
    }

    [[nodiscard]] I &operator*() const { return *operator->(); }

  private:
    friend struct RefAccess;
    I *ptr_ = nullptr;
};

struct RefAccess {
    template <typename I, bool Early>
    static void bind(Reference<I, Early> &ref,
                     std::type_identity_t<I> *ptr) noexcept {
        ref.ptr_ = ptr;
    }
};

} // namespace detail

template <typename I> using PreRef = detail::Reference<I, true>;
template <typename I> using Ref = detail::Reference<I, false>;

} // namespace pin
