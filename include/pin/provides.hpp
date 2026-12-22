#pragma once

namespace pin {

template <typename... Interfaces> struct Provides : Interfaces... {};

} // namespace pin
