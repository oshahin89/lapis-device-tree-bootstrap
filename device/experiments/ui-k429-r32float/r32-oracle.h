#ifndef LAPIS_R32_ORACLE_H
#define LAPIS_R32_ORACLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { r32_side = 64, r32_half = r32_side / 2 };
enum r32_value { R32_ZERO = 0, R32_QUARTER = 0x3e800000, R32_HALF = 0x3f000000 };

struct r32_mismatch {
	unsigned x, y;
	uint32_t actual, expected;
};

static inline bool
r32_covered(unsigned x, unsigned y, unsigned phase)
{
	return x < r32_half && y / r32_half == phase;
}

static inline bool
r32_check(const uint32_t *words, size_t stride, uint32_t background, bool drawn,
    unsigned phase, struct r32_mismatch *bad)
{
	for (unsigned y = 0; y < r32_side; ++y)
		for (unsigned x = 0; x < r32_side; ++x) {
			uint32_t expected = drawn && r32_covered(x, y, phase) ? R32_HALF : background;
			uint32_t actual = words[y * stride + x];
			if (actual != expected) {
				*bad = (struct r32_mismatch){ x, y, actual, expected };
				return false;
			}
		}
	return true;
}

#endif
