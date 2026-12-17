#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "retained.h"

static void
send(struct k439_retention *state, const char *line)
{
	for (const char *p = line; *p; ++p)
		k439_feed(state, *p);
}

int
main(void)
{
	struct k439_retention state = {0};
	send(&state, "K439R 00 pending\nK439R 08 wait");
	assert(!state.rows[8][0]);
	send(&state, "=1 status=0\nK439R 00 px=3400 bad=0/0\n");
	send(&state, "unrelated log K439R 00 bogus\nK439R 32 outside\n");
	send(&state, "K439R 27 ");
	for (unsigned i = 0; i < 300; ++i)
		k439_feed(&state, 'a');
	send(&state, "\nK439R 28 fail tail=3\n");
	for (unsigned i = 0; i < 250000; ++i)
		send(&state, "ordinary console output\n");
	assert(!strcmp(state.rows[0], "px=3400 bad=0/0"));
	assert(!strcmp(state.rows[8], "wait=1 status=0"));
	assert(!state.rows[27][0]);
	assert(!strcmp(state.rows[28], "fail tail=3"));
	state.length = 0;
	state.discard = 1;
	send(&state, "K439R 00 truncated\nK439R 27 valid\n");
	assert(!strcmp(state.rows[0], "px=3400 bad=0/0"));
	assert(!strcmp(state.rows[27], "valid"));
	puts("K439 retention passed over more than one ring of console traffic");
	return 0;
}
