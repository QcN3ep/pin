#pragma once

namespace pin {

// Only interfaces named in a direct Provides base are exported.
template <typename... Interfaces> struct Provides : Interfaces... {};

} // namespace pin
