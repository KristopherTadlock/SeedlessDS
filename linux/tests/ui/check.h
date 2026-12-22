// CHECK(condition) and CHECK_EQUAL(have, want) for the C++ tests. A test ends
// with `return check_result("its name")`.
#pragma once

#include <iostream>
#include <sstream>
#include <string>

inline int check_failures;

template <typename T>
std::string check_text(const T &value)
{
    std::ostringstream out;
    out << std::boolalpha << value;
    return out.str();
}

#define CHECK(condition) do { \
    if (!(condition)) { \
        check_failures++; \
        std::cerr << "FAILED: " << __FILE__ << ":" << __LINE__ << ": " << #condition << "\n"; \
    } \
} while (0)

#define CHECK_EQUAL(have, want) do { \
    const std::string have_ = check_text(have), want_ = check_text(want); \
    if (have_ != want_) { \
        check_failures++; \
        std::cerr << "FAILED: " << __FILE__ << ":" << __LINE__ << ": " << #have << " is \"" << have_ \
                  << "\", wanted \"" << want_ << "\"\n"; \
    } \
} while (0)

inline int check_result(const char *name)
{
    std::cout << name << ": " << (check_failures ? "FAILED" : "all right") << std::endl;
    return check_failures != 0;
}
