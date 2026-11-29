// Tiny zero-dependency test harness (keeps CI offline and reproducible).
#pragma once

#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace ft {

struct TestCase {
    const char* name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}
inline int& failures() {
    static int f = 0;
    return f;
}

struct Registrar {
    Registrar(const char* n, std::function<void()> f) { registry().push_back({n, std::move(f)}); }
};

inline void fail(const char* file, int line, const std::string& msg) {
    ++failures();
    std::cerr << "    FAIL " << file << ":" << line << "  " << msg << "\n";
}

}  // namespace ft

#define FT_CAT2(a, b) a##b
#define FT_CAT(a, b) FT_CAT2(a, b)
#define TEST(name)                                                         \
    static void FT_CAT(test_fn_, __LINE__)();                              \
    static ft::Registrar FT_CAT(test_reg_, __LINE__)(name, &FT_CAT(test_fn_, __LINE__)); \
    static void FT_CAT(test_fn_, __LINE__)()

#define CHECK(cond)                                         \
    do {                                                    \
        if (!(cond)) ft::fail(__FILE__, __LINE__, #cond);   \
    } while (0)

#define CHECK_MSG(cond, msg)                                              \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::ostringstream os_;                                       \
            os_ << #cond << "  -- " << msg;                               \
            ft::fail(__FILE__, __LINE__, os_.str());                      \
        }                                                                 \
    } while (0)
