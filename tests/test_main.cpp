// SPDX-License-Identifier: GPL-2.0-or-later
#include "sp_test.hpp"

#include <cstring>

int main(int argc, char **argv)
{
	const char *filter = argc > 1 ? argv[1] : nullptr;
	int run = 0;
	for (const auto &c : sptest::registry()) {
		if (filter && !std::strstr(c.name, filter))
			continue;
		const int before = sptest::failures();
		std::printf("[ RUN  ] %s\n", c.name);
		c.fn();
		std::printf("[ %s ] %s\n", sptest::failures() == before ? " OK " : "FAIL", c.name);
		++run;
	}
	std::printf("\n%d test case(s) run, %d check failure(s)\n", run, sptest::failures());
	return sptest::failures() == 0 && run > 0 ? 0 : 1;
}
