#pragma once
// Minimal test helpers (no external framework).
#include <stdio.h>
#include <stdlib.h>

#include <string>
#include <vector>

#include "TinyHID.h"

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    g_checks++;                                                        \
    if (!(cond)) {                                                     \
      g_failures++;                                                    \
      fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                  \
  } while (0)

#define CHECK_EQ(a, b)                                                                              \
  do {                                                                                              \
    g_checks++;                                                                                     \
    long long _a = (long long)(a), _b = (long long)(b);                                             \
    if (_a != _b) {                                                                                 \
      g_failures++;                                                                                 \
      fprintf(stderr, "%s:%d: CHECK_EQ failed: %s == %s (%lld != %lld)\n", __FILE__, __LINE__, #a, #b, _a, _b); \
    }                                                                                               \
  } while (0)

#define TEST(name) static void name()
#define RUN(name)                      \
  do {                                 \
    int _before = g_failures;          \
    name();                            \
    printf("%s %s\n", g_failures == _before ? "[ OK ]" : "[FAIL]", #name); \
  } while (0)

static int testResult() {
  printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures ? 1 : 0;
}

/// Input that emits what the test tells it to.
class TestInput : public thid::HIDInput {
 public:
  bool begin() override { return true; }
  const char* name() const override { return "test-in"; }
  void send(const thid::HIDEvent& e) { emit(e); }
  void sendDescriptor(const uint8_t* d, size_t n, uint8_t dev) { emitDescriptor(d, n, dev); }
};

/// Output that records everything it gets.
class RecordingOutput : public thid::HIDOutput {
 public:
  explicit RecordingOutput(uint16_t mask = thid::kAllEvents) : mask_(mask) {}
  bool begin() override { return true; }
  const char* name() const override { return "record"; }
  uint16_t supportedMask() const override { return mask_; }
  bool write(const thid::HIDEvent& e) override {
    events.push_back(e);
    return true;
  }
  std::vector<thid::HIDEvent> events;
  uint16_t mask_;
};

/// ReportOutput that records the reports.
class RecordingReportOutput : public thid::ReportOutput {
 public:
  struct Report {
    uint8_t id;
    std::vector<uint8_t> data;
  };
  bool begin() override { return true; }
  const char* name() const override { return "reports"; }
  std::vector<Report> reports;

 protected:
  bool sendReport(uint8_t id, const uint8_t* d, size_t n) override {
    reports.push_back({id, std::vector<uint8_t>(d, d + n)});
    return true;
  }
};
