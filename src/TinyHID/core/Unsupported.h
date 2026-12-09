#pragma once
/**
 * @file Unsupported.h
 * @brief Placeholder classes for features the current platform does not have.
 */

namespace thid {

/// Always false, but only known when the template is instantiated (for static_assert).
template <typename... T>
struct DependentFalse {
  static constexpr bool value = false;
};

}  // namespace thid

/**
 * @brief Declares `Name` as a class that cannot be created: creating an object stops the
 * compilation with `Message`. Including the header is fine; only using the class fails.
 */
#define THID_UNSUPPORTED(Name, Message)                                        \
  struct Name {                                                                \
    template <typename... Args>                                                \
    explicit Name(Args&&...) {                                                 \
      static_assert(::thid::DependentFalse<Args...>::value, #Name ": " Message); \
    }                                                                          \
  }
