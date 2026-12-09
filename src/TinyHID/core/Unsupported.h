#pragma once
/**
 * @file Unsupported.h
 * @brief Placeholder classes for features the current platform does not have.
 */
#include "HIDInput.h"
#include "HIDOutput.h"

namespace thid {

/// Always false, but only known when the template is instantiated (for static_assert).
template <typename... T>
struct DependentFalse {
  static constexpr bool value = false;
};

}  // namespace thid

/**
 * @brief Declares `Name` as an input that cannot be created: creating an object stops the
 * compilation with `Message`. Including the header is fine; only using the class fails.
 */
#define THID_UNSUPPORTED_INPUT(Name, Message)                                    \
  struct Name : public ::thid::HIDInput {                                        \
    template <typename... Args>                                                  \
    explicit Name(Args&&...) {                                                   \
      static_assert(::thid::DependentFalse<Args...>::value, #Name ": " Message); \
    }                                                                            \
    bool begin() override { return false; }                                      \
    const char* name() const override { return #Name; }                          \
  }

/// Like THID_UNSUPPORTED_INPUT, for an output.
#define THID_UNSUPPORTED_OUTPUT(Name, Message)                                   \
  struct Name : public ::thid::HIDOutput {                                       \
    template <typename... Args>                                                  \
    explicit Name(Args&&...) {                                                   \
      static_assert(::thid::DependentFalse<Args...>::value, #Name ": " Message); \
    }                                                                            \
    bool begin() override { return false; }                                      \
    const char* name() const override { return #Name; }                          \
    bool write(const ::thid::HIDEvent&) override { return false; }               \
  }
