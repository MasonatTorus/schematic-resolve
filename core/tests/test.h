// Minimal test harness: TEST(name) { CHECK(...); } and a runner that prints
// pass/fail counts.
#pragma once
#include <cstdio>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace srtest {

struct Case {
  const char* name;
  std::function<void()> fn;
};
std::vector<Case>& registry();
struct Reg {
  Reg(const char* n, std::function<void()> f) { registry().push_back({n, std::move(f)}); }
};
void fail(const char* file, int line, const std::string& msg);
extern int g_checks;
std::string dataDir();  // core/tests/golden
std::string outDir();   // build output directory for test artefacts
bool updateGoldens();

}  // namespace srtest

#define SR_CAT2(a, b) a##b
#define SR_CAT(a, b) SR_CAT2(a, b)
#define TEST(name)                                                   \
  static void name();                                                \
  static srtest::Reg SR_CAT(reg_, name)(#name, name);                \
  static void name()
#define CHECK(cond)                                                          \
  do {                                                                       \
    ++srtest::g_checks;                                                      \
    if (!(cond)) srtest::fail(__FILE__, __LINE__, "CHECK(" #cond ")");       \
  } while (0)
#define CHECK_MSG(cond, msg)                                                 \
  do {                                                                       \
    ++srtest::g_checks;                                                      \
    if (!(cond)) {                                                           \
      std::ostringstream os_;                                                \
      os_ << "CHECK(" #cond ") " << msg;                                     \
      srtest::fail(__FILE__, __LINE__, os_.str());                           \
    }                                                                        \
  } while (0)
#define CHECK_NEAR(a, b, tol)                                                \
  do {                                                                       \
    ++srtest::g_checks;                                                      \
    const double a_ = (a), b_ = (b);                                         \
    if (!(std::fabs(a_ - b_) <= (tol))) {                                    \
      std::ostringstream os_;                                                \
      os_.precision(17);                                                     \
      os_ << #a " = " << a_ << " vs " #b " = " << b_ << " (tol " << (tol) << ")"; \
      srtest::fail(__FILE__, __LINE__, os_.str());                           \
    }                                                                        \
  } while (0)
