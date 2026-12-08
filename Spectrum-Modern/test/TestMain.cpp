#include <string.h>

#include "TestHarness.h"

namespace test {

namespace {
int gFailures = 0;
const char* gCurrent = "";
}  // namespace

std::vector<TestCase>& registry() {
  static std::vector<TestCase> tests;
  return tests;
}

void fail(const char* file, int line, const char* message) {
  ++gFailures;
  printf("  FAILED %s (%s:%d): %s\n", gCurrent, file, line, message);
}

void failValues(const char* file, int line, const char* expression, double actual, double expected) {
  ++gFailures;
  printf("  FAILED %s (%s:%d): %s  [actual %.6g, expected %.6g]\n", gCurrent, file, line, expression, actual,
         expected);
}

}  // namespace test

int main(int argc, char** argv) {
  // Optional argument: run only tests whose name contains this text.
  const char* filter = argc > 1 ? argv[1] : nullptr;
  int run = 0;
  for (size_t i = 0; i < test::registry().size(); ++i) {
    const test::TestCase& entry = test::registry()[i];
    if (filter != nullptr && strstr(entry.name, filter) == nullptr) continue;
    test::gCurrent = entry.name;
    const int before = test::gFailures;
    entry.function();
    ++run;
    printf("%s %s\n", test::gFailures == before ? "ok    " : "FAIL  ", entry.name);
  }
  printf("\n%d tests, %d failed checks\n", run, test::gFailures);
  return test::gFailures == 0 ? 0 : 1;
}
