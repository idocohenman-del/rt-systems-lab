// mini_test.hpp - a tiny unit-test framework (GoogleTest isn't installed here).
// Usage:
//   TEST(my_test) { CHECK(1 + 1 == 2); CHECK_NEAR(x, 1.0, 0.01); }
//   int main() { return mini_test::run_all(); }
#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace mini_test {

struct Case {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}
inline int& failures() {
    static int f = 0;
    return f;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

inline int run_all() {
    int failed_cases = 0;
    for (auto& c : registry()) {
        int before = failures();
        c.fn();
        bool ok = failures() == before;
        std::printf("[%s] %s\n", ok ? " PASS " : " FAIL ", c.name.c_str());
        if (!ok) ++failed_cases;
    }
    std::printf("%zu tests, %d failed\n", registry().size(), failed_cases);
    return failed_cases == 0 ? 0 : 1;
}

}  // namespace mini_test

#define TEST(name)                                                         \
    static void name();                                                    \
    static mini_test::Registrar name##_registrar(#name, name);             \
    static void name()

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::printf("    %s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);     \
            ++mini_test::failures();                                                     \
        }                                                                                \
    } while (0)

#define CHECK_NEAR(a, b, tol) CHECK(std::fabs((a) - (b)) <= (tol))
