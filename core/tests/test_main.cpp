#include <cstdlib>
#include <cstring>
#include <stdexcept>

#include "test.h"

namespace srtest {
std::vector<Case>& registry() {
  static std::vector<Case> r;
  return r;
}
int g_checks = 0;
static int g_failures = 0;
static bool g_update = false;
struct Abort {};
void fail(const char* file, int line, const std::string& msg) {
  ++g_failures;
  if (g_failures < 400) std::printf("    FAIL %s:%d: %s\n", file, line, msg.c_str());
}
std::string dataDir() { return SR_GOLDEN_DIR; }
std::string outDir() { return SR_TEST_OUT_DIR; }
bool updateGoldens() { return g_update; }
}  // namespace srtest

int main(int argc, char** argv) {
  const char* filter = nullptr;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--update-goldens")) srtest::g_update = true;
    else filter = argv[i];
  }
  int passed = 0, failed = 0;
  for (auto& c : srtest::registry()) {
    if (filter && !std::strstr(c.name, filter)) continue;
    const int before = srtest::g_failures;
    std::printf("[ RUN  ] %s\n", c.name);
    std::fflush(stdout);
    try {
      c.fn();
    } catch (const std::exception& e) {
      srtest::fail(c.name, 0, std::string("exception: ") + e.what());
    }
    if (srtest::g_failures == before) {
      ++passed;
      std::printf("[  OK  ] %s\n", c.name);
    } else {
      ++failed;
      std::printf("[ FAIL ] %s (%d failed checks)\n", c.name, srtest::g_failures - before);
    }
  }
  std::printf("\n%d tests passed, %d failed (%d checks, %d failed)\n", passed, failed, srtest::g_checks,
              srtest::g_failures);
  return failed ? 1 : 0;
}
