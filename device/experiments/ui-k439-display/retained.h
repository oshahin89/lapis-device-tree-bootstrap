/* Parser for fixed-size K439 console records. Used only by the SWEETLOG writer. */
#define K439_RECORD_COUNT 32
#define K439_RECORD_BYTES 120
#define K439_HEADER_OFFSET 64

struct k439_retention {
	char rows[K439_RECORD_COUNT][K439_RECORD_BYTES];
	char line[K439_RECORD_BYTES + 8];
	unsigned length;
	int discard;
};

static void
k439_feed(struct k439_retention *state, char c)
{
	static const char prefix[] = "K439R ";
	if (c != '\n') {
		if (state->discard)
			return;
		if (state->length == sizeof(state->line) ||
		    (unsigned char)c < 32 || (unsigned char)c > 126 ||
		    (state->length < sizeof(prefix) - 1 && c != prefix[state->length])) {
			state->discard = 1;
			return;
		}
		state->line[state->length++] = c;
		return;
	}
	if (!state->discard && state->length >= 10) {
		const char *line = state->line;
		unsigned first = (unsigned)(line[6] - '0');
		unsigned second = (unsigned)(line[7] - '0');
		unsigned slot = first * 10 + second;
		unsigned bytes = state->length - 9;
		if (first < 10 && second < 10 && slot < K439_RECORD_COUNT &&
		    line[8] == ' ' && bytes < K439_RECORD_BYTES) {
			for (unsigned i = 0; i < K439_RECORD_BYTES; ++i)
				state->rows[slot][i] = i < bytes ? line[i + 9] : 0;
		}
	}
	state->length = 0;
	state->discard = 0;
}
