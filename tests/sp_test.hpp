// SPDX-License-Identifier: GPL-2.0-or-later
// Minimal self-contained test harness (no external dependency).
#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace sptest {

struct Case {
	const char *name;
	std::function<void()> fn;
};

inline std::vector<Case> &registry()
{
	static std::vector<Case> r;
	return r;
}

inline int &failures()
{
	static int f = 0;
	return f;
}

struct Registrar {
	Registrar(const char *name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

inline void fail(const char *file, int line, const std::string &msg)
{
	++failures();
	std::fprintf(stderr, "  FAILED %s:%d: %s\n", file, line, msg.c_str());
}

} // namespace sptest

#define SP_CONCAT2(a, b) a##b
#define SP_CONCAT(a, b) SP_CONCAT2(a, b)
#define TEST_CASE(name)                                                                     \
	static void SP_CONCAT(sp_test_fn_, __LINE__)();                                     \
	static sptest::Registrar SP_CONCAT(sp_test_reg_, __LINE__)(name, &SP_CONCAT(sp_test_fn_, __LINE__)); \
	static void SP_CONCAT(sp_test_fn_, __LINE__)()

#define CHECK(expr)                                                         \
	do {                                                                \
		if (!(expr))                                                \
			sptest::fail(__FILE__, __LINE__, "CHECK(" #expr ")"); \
	} while (0)

#define CHECK_EQ(a, b)                                                                  \
	do {                                                                            \
		const auto &sp_a_ = (a);                                                \
		const auto &sp_b_ = (b);                                                \
		if (!(sp_a_ == sp_b_)) {                                                \
			std::ostringstream sp_os_;                                      \
			sp_os_ << "CHECK_EQ(" #a ", " #b ")";                           \
			sptest::fail(__FILE__, __LINE__, sp_os_.str());                 \
		}                                                                       \
	} while (0)

#define CHECK_NEAR(a, b, eps)                                                                    \
	do {                                                                                     \
		const double sp_a_ = static_cast<double>(a);                                     \
		const double sp_b_ = static_cast<double>(b);                                     \
		if (std::fabs(sp_a_ - sp_b_) > (eps)) {                                          \
			std::ostringstream sp_os_;                                               \
			sp_os_ << "CHECK_NEAR(" #a ", " #b ") " << sp_a_ << " vs " << sp_b_;     \
			sptest::fail(__FILE__, __LINE__, sp_os_.str());                          \
		}                                                                                \
	} while (0)
