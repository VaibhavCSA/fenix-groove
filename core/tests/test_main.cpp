#include "TestFramework.h"

int main() {
    int run = 0;
    for (auto& t : ft::registry()) {
        const int before = ft::failures();
        t.fn();
        ++run;
        std::cout << (ft::failures() == before ? "[ OK ] " : "[FAIL] ") << t.name << "\n";
    }
    std::cout << "\n" << run << " tests, " << ft::failures() << " failed checks\n";
    return ft::failures() == 0 ? 0 : 1;
}
