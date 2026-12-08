// Minimal unit-test harness (no external dependencies).
//
//   TEST(name) { CHECK(condition); CHECK_EQ(a, b); CHECK_NEAR(a, b, tolerance); }
//
// Every TEST registers itself; TestMain.cpp runs them all and returns a
// non-zero exit code if any check failed.
#pragma once

#include <stdio.h>

#include <vector>

namespace test {

struct TestCase {
  const char* name;
  void (*function)();
};

std::vector<TestCase>& registry();
void fail(const char* file, int line, const char* message);
void failValues(const char* file, int line, const char* expression, double actual, double expected);

struct Registrar {
  Registrar(const char* name, void (*function)()) {
    TestCase entry = {name, function};
    registry().push_back(entry);
  }
};

}  // namespace test

#define TEST(name)                                                  \
  static void name();                                               \
  static ::test::Registrar name##_registrar(#name, &name);          \
  static void name()

#define CHECK(condition)                                            \
  do {                                                              \
    if (!(condition)) ::test::fail(__FILE__, __LINE__, #condition); \
  } while (0)

#define CHECK_EQ(actual, expected)                                                                   \
  do {                                                                                               \
    const double check_actual_ = static_cast<double>(actual);                                        \
    const double check_expected_ = static_cast<double>(expected);                                    \
    if (!(check_actual_ == check_expected_))                                                         \
      ::test::failValues(__FILE__, __LINE__, #actual " == " #expected, check_actual_, check_expected_); \
  } while (0)

#define CHECK_NEAR(actual, expected, tolerance)                                                     \
  do {                                                                                              \
    const double check_actual_ = static_cast<double>(actual);                                       \
    const double check_expected_ = static_cast<double>(expected);                                   \
    const double check_diff_ = check_actual_ - check_expected_;                                     \
    if (!(check_diff_ <= static_cast<double>(tolerance) && -check_diff_ <= static_cast<double>(tolerance))) \
      ::test::failValues(__FILE__, __LINE__, #actual " ~= " #expected, check_actual_, check_expected_); \
  } while (0)
