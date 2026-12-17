#include "r32-oracle.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int
main(void)
{
	enum { stride = r32_side + 7 };
	uint32_t words[r32_side * stride];
	struct r32_mismatch bad;
	memset(words, 0, sizeof(words));
	assert(r32_check(words, stride, R32_ZERO, false, 0, &bad));
	assert(!r32_check(words, stride, R32_QUARTER, false, 0, &bad));
	assert(bad.x == 0 && bad.y == 0 && bad.actual == R32_ZERO && bad.expected == R32_QUARTER);

	for (unsigned phase = 0; phase < 2; ++phase) {
		for (unsigned y = 0; y < r32_side; ++y)
			for (unsigned x = 0; x < r32_side; ++x)
				words[y * stride + x] = x < 32 && y >= phase * 32 && y < phase * 32 + 32 ?
				    R32_HALF : R32_QUARTER;
		assert(r32_check(words, stride, R32_QUARTER, true, phase, &bad));
		assert(!r32_check(words, stride, R32_QUARTER, true, phase ^ 1, &bad));
		assert(bad.x == 0 && bad.y == 0);
		unsigned y = phase * 32 + 31;
		words[y * stride + 31] = 0x3f000001;
		assert(!r32_check(words, stride, R32_QUARTER, true, phase, &bad));
		assert(bad.x == 31 && bad.y == y && bad.actual == 0x3f000001 && bad.expected == R32_HALF);
	}
	memset(words, 0xa5, sizeof(words));
	assert(!r32_check(words, stride, R32_ZERO, false, 0, &bad));
	assert(bad.actual == 0xa5a5a5a5);
	puts("PASS R32 raw oracle: both quadrants, padded rows, one-bit mismatch, untouched buffer");
}
