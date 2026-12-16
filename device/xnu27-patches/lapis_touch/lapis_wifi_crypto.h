/*
 * What WPA2 with a passphrase needs of cryptography, for lapis_wifi.c's handshake: SHA-1, HMAC-SHA1, PBKDF2 (the key of
 * the passphrase and the network's name), IEEE 802.11's PRF (the pairwise keys of the key and both nonces), and AES-128
 * key unwrap (RFC 3394: the group key in message 3). All of it here, plain C with no kernel services, so that it does
 * not depend on corecrypto being registered, and so that tools/lapis_wifi_crypto_test.c checks it on the build machine
 * against the standards' test vectors.
 */
#ifndef LAPIS_WIFI_CRYPTO_H
#define LAPIS_WIFI_CRYPTO_H

/* ---- SHA-1 (FIPS 180-4) ---- */

struct lwc_sha1 {
	uint32_t h[5];
	uint64_t length;
	uint8_t block[64];
	unsigned used;
};

static uint32_t
lwc_rol(uint32_t x, unsigned n)
{
	return (x << n) | (x >> (32u - n));
}

static void
lwc_sha1_block(struct lwc_sha1 *s, const uint8_t *p)
{
	uint32_t w[80], a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4];

	for (unsigned i = 0; i < 16; i++) {
		w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
	}
	for (unsigned i = 16; i < 80; i++) {
		w[i] = lwc_rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
	}
	for (unsigned i = 0; i < 80; i++) {
		uint32_t f, k;
		if (i < 20) {
			f = (b & c) | (~b & d);
			k = 0x5a827999u;
		} else if (i < 40) {
			f = b ^ c ^ d;
			k = 0x6ed9eba1u;
		} else if (i < 60) {
			f = (b & c) | (b & d) | (c & d);
			k = 0x8f1bbcdcu;
		} else {
			f = b ^ c ^ d;
			k = 0xca62c1d6u;
		}
		uint32_t t = lwc_rol(a, 5) + f + e + k + w[i];
		e = d;
		d = c;
		c = lwc_rol(b, 30);
		b = a;
		a = t;
	}
	s->h[0] += a;
	s->h[1] += b;
	s->h[2] += c;
	s->h[3] += d;
	s->h[4] += e;
}

static void
lwc_sha1_init(struct lwc_sha1 *s)
{
	s->h[0] = 0x67452301u;
	s->h[1] = 0xefcdab89u;
	s->h[2] = 0x98badcfeu;
	s->h[3] = 0x10325476u;
	s->h[4] = 0xc3d2e1f0u;
	s->length = 0;
	s->used = 0;
}

static void
lwc_sha1_update(struct lwc_sha1 *s, const uint8_t *p, size_t n)
{
	s->length += n;
	while (n) {
		unsigned take = (unsigned)(64u - s->used < n ? 64u - s->used : n);
		for (unsigned i = 0; i < take; i++) {
			s->block[s->used + i] = p[i];
		}
		s->used += take;
		p += take;
		n -= take;
		if (s->used == 64) {
			lwc_sha1_block(s, s->block);
			s->used = 0;
		}
	}
}

static void
lwc_sha1_final(struct lwc_sha1 *s, uint8_t out[20])
{
	uint64_t bits = s->length * 8u;
	uint8_t pad = 0x80, zero = 0, len[8];

	lwc_sha1_update(s, &pad, 1);
	while (s->used != 56) {
		lwc_sha1_update(s, &zero, 1);
	}
	for (unsigned i = 0; i < 8; i++) {
		len[i] = (uint8_t)(bits >> (56 - 8 * i));
	}
	lwc_sha1_update(s, len, 8);
	for (unsigned i = 0; i < 5; i++) {
		out[4 * i] = (uint8_t)(s->h[i] >> 24);
		out[4 * i + 1] = (uint8_t)(s->h[i] >> 16);
		out[4 * i + 2] = (uint8_t)(s->h[i] >> 8);
		out[4 * i + 3] = (uint8_t)s->h[i];
	}
}

/* ---- HMAC-SHA1 (RFC 2104), over up to three pieces ---- */

static void
lwc_hmac_sha1(const uint8_t *key, size_t key_length, const uint8_t *p1, size_t n1, const uint8_t *p2, size_t n2,
    const uint8_t *p3, size_t n3, uint8_t out[20])
{
	uint8_t k[64], pad[64], inner[20];
	struct lwc_sha1 s;

	for (unsigned i = 0; i < 64; i++) {
		k[i] = 0;
	}
	if (key_length > 64) {
		lwc_sha1_init(&s);
		lwc_sha1_update(&s, key, key_length);
		lwc_sha1_final(&s, k);
	} else {
		for (size_t i = 0; i < key_length; i++) {
			k[i] = key[i];
		}
	}
	for (unsigned i = 0; i < 64; i++) {
		pad[i] = k[i] ^ 0x36u;
	}
	lwc_sha1_init(&s);
	lwc_sha1_update(&s, pad, 64);
	lwc_sha1_update(&s, p1, n1);
	if (n2) {
		lwc_sha1_update(&s, p2, n2);
	}
	if (n3) {
		lwc_sha1_update(&s, p3, n3);
	}
	lwc_sha1_final(&s, inner);
	for (unsigned i = 0; i < 64; i++) {
		pad[i] = k[i] ^ 0x5cu;
	}
	lwc_sha1_init(&s);
	lwc_sha1_update(&s, pad, 64);
	lwc_sha1_update(&s, inner, 20);
	lwc_sha1_final(&s, out);
	for (unsigned i = 0; i < 64; i++) {
		k[i] = pad[i] = 0;
	}
}

/* ---- the PSK of a passphrase: PBKDF2-HMAC-SHA1, 4096 rounds, 32 bytes (IEEE 802.11 J.4) ---- */

static void
lwc_pbkdf2_psk(const uint8_t *passphrase, size_t passphrase_length, const uint8_t *ssid, size_t ssid_length,
    uint8_t pmk[32])
{
	for (uint8_t block = 1; block <= 2; block++) {
		uint8_t count[4] = { 0, 0, 0, block }, u[20], t[20];
		lwc_hmac_sha1(passphrase, passphrase_length, ssid, ssid_length, count, 4, NULL, 0, u);
		for (unsigned i = 0; i < 20; i++) {
			t[i] = u[i];
		}
		for (unsigned round = 1; round < 4096; round++) {
			lwc_hmac_sha1(passphrase, passphrase_length, u, 20, NULL, 0, NULL, 0, u);
			for (unsigned i = 0; i < 20; i++) {
				t[i] ^= u[i];
			}
		}
		for (unsigned i = 0; i < (block == 1 ? 20u : 12u); i++) {
			pmk[(block - 1) * 20 + i] = t[i];
		}
	}
}

/* ---- PRF-n (IEEE 802.11 12.7.1.2): HMAC-SHA1(key, label || 0 || data || i) ---- */

static void
lwc_prf(const uint8_t *key, size_t key_length, const char *label, const uint8_t *data, size_t data_length, uint8_t *out,
    size_t out_length)
{
	uint8_t text[128], digest[20];
	size_t label_length = 0, at = 0;

	while (label[label_length]) {
		text[label_length] = (uint8_t)label[label_length];
		label_length++;
	}
	text[label_length] = 0;
	for (size_t i = 0; i < data_length; i++) {
		text[label_length + 1 + i] = data[i];
	}
	size_t n = label_length + 1 + data_length;
	for (uint8_t i = 0; at < out_length; i++) {
		text[n] = i;
		lwc_hmac_sha1(key, key_length, text, n + 1, NULL, 0, NULL, 0, digest);
		for (unsigned j = 0; j < 20 && at < out_length; j++) {
			out[at++] = digest[j];
		}
	}
}

/* ---- AES-128 (FIPS 197): the decryption key unwrap needs, and encryption to check it ---- */

struct lwc_aes {
	uint8_t round_key[176];
};

static uint8_t lwc_sbox[256], lwc_inv_sbox[256];

static uint8_t
lwc_xtime(uint8_t x)
{
	return (uint8_t)((x << 1) ^ ((x & 0x80u) ? 0x1bu : 0u));
}

static uint8_t
lwc_mul(uint8_t a, uint8_t b)
{
	uint8_t r = 0;
	while (b) {
		if (b & 1u) {
			r ^= a;
		}
		a = lwc_xtime(a);
		b >>= 1;
	}
	return r;
}

static void
lwc_aes_tables(void)
{
	if (lwc_sbox[0] == 0x63u) {
		return;
	}
	for (unsigned x = 0; x < 256; x++) {
		uint8_t inverse = 0;
		for (unsigned y = 1; x && y < 256; y++) {
			if (lwc_mul((uint8_t)x, (uint8_t)y) == 1) {
				inverse = (uint8_t)y;
				break;
			}
		}
		uint8_t s = inverse;
		uint8_t r = inverse;
		for (unsigned i = 0; i < 4; i++) {
			r = (uint8_t)((r << 1) | (r >> 7));
			s ^= r;
		}
		s ^= 0x63u;
		lwc_sbox[x] = s;
		lwc_inv_sbox[s] = (uint8_t)x;
	}
}

static void
lwc_aes_key(struct lwc_aes *a, const uint8_t key[16])
{
	uint8_t rcon = 1;

	lwc_aes_tables();
	for (unsigned i = 0; i < 16; i++) {
		a->round_key[i] = key[i];
	}
	for (unsigned i = 16; i < 176; i += 4) {
		uint8_t t[4] = { a->round_key[i - 4], a->round_key[i - 3], a->round_key[i - 2], a->round_key[i - 1] };
		if (i % 16 == 0) {
			uint8_t first = t[0];
			t[0] = (uint8_t)(lwc_sbox[t[1]] ^ rcon);
			t[1] = lwc_sbox[t[2]];
			t[2] = lwc_sbox[t[3]];
			t[3] = lwc_sbox[first];
			rcon = lwc_xtime(rcon);
		}
		for (unsigned j = 0; j < 4; j++) {
			a->round_key[i + j] = a->round_key[i - 16 + j] ^ t[j];
		}
	}
}

static void
lwc_aes_encrypt(const struct lwc_aes *a, uint8_t b[16])
{
	for (unsigned i = 0; i < 16; i++) {
		b[i] ^= a->round_key[i];
	}
	for (unsigned round = 1; round <= 10; round++) {
		uint8_t t[16];
		for (unsigned i = 0; i < 16; i++) {
			t[i] = lwc_sbox[b[(i + 4 * (i % 4)) % 16]];   /* SubBytes, ShiftRows */
		}
		for (unsigned c = 0; c < 4 && round < 10; c++) {
			uint8_t *col = t + 4 * c, x0 = col[0], x1 = col[1], x2 = col[2], x3 = col[3];
			col[0] = (uint8_t)(lwc_xtime(x0) ^ lwc_xtime(x1) ^ x1 ^ x2 ^ x3);
			col[1] = (uint8_t)(x0 ^ lwc_xtime(x1) ^ lwc_xtime(x2) ^ x2 ^ x3);
			col[2] = (uint8_t)(x0 ^ x1 ^ lwc_xtime(x2) ^ lwc_xtime(x3) ^ x3);
			col[3] = (uint8_t)(lwc_xtime(x0) ^ x0 ^ x1 ^ x2 ^ lwc_xtime(x3));
		}
		for (unsigned i = 0; i < 16; i++) {
			b[i] = t[i] ^ a->round_key[16 * round + i];
		}
	}
}

static void
lwc_aes_decrypt(const struct lwc_aes *a, uint8_t b[16])
{
	for (unsigned i = 0; i < 16; i++) {
		b[i] ^= a->round_key[160 + i];
	}
	for (int round = 9; round >= 0; round--) {
		uint8_t t[16];
		for (unsigned i = 0; i < 16; i++) {
			t[(i + 4 * (i % 4)) % 16] = lwc_inv_sbox[b[i]];       /* InvShiftRows, InvSubBytes */
		}
		for (unsigned i = 0; i < 16; i++) {
			t[i] ^= a->round_key[16 * round + i];
		}
		for (unsigned c = 0; c < 4 && round > 0; c++) {
			uint8_t *col = t + 4 * c, x0 = col[0], x1 = col[1], x2 = col[2], x3 = col[3];
			col[0] = (uint8_t)(lwc_mul(x0, 14) ^ lwc_mul(x1, 11) ^ lwc_mul(x2, 13) ^ lwc_mul(x3, 9));
			col[1] = (uint8_t)(lwc_mul(x0, 9) ^ lwc_mul(x1, 14) ^ lwc_mul(x2, 11) ^ lwc_mul(x3, 13));
			col[2] = (uint8_t)(lwc_mul(x0, 13) ^ lwc_mul(x1, 9) ^ lwc_mul(x2, 14) ^ lwc_mul(x3, 11));
			col[3] = (uint8_t)(lwc_mul(x0, 11) ^ lwc_mul(x1, 13) ^ lwc_mul(x2, 9) ^ lwc_mul(x3, 14));
		}
		for (unsigned i = 0; i < 16; i++) {
			b[i] = t[i];
		}
	}
}

/* RFC 3394 unwrap: `length` bytes of wrapped data (n+1 blocks of 8) into length-8 bytes; false if the check fails */
static int
lwc_aes_unwrap(const uint8_t kek[16], const uint8_t *in, size_t length, uint8_t *out)
{
	struct lwc_aes a;
	uint8_t A[8], B[16];
	size_t n = length / 8u - 1u;

	if (length < 24 || length % 8) {
		return 0;
	}
	lwc_aes_key(&a, kek);
	for (unsigned i = 0; i < 8; i++) {
		A[i] = in[i];
	}
	for (size_t i = 0; i < n * 8; i++) {
		out[i] = in[8 + i];
	}
	for (int j = 5; j >= 0; j--) {
		for (size_t i = n; i >= 1; i--) {
			uint64_t t = (uint64_t)n * (uint64_t)j + i;
			for (unsigned k = 0; k < 8; k++) {
				B[k] = A[k] ^ (uint8_t)(t >> (56 - 8 * k));
				B[8 + k] = out[(i - 1) * 8 + k];
			}
			lwc_aes_decrypt(&a, B);
			for (unsigned k = 0; k < 8; k++) {
				A[k] = B[k];
				out[(i - 1) * 8 + k] = B[8 + k];
			}
		}
	}
	for (unsigned i = 0; i < 176; i++) {
		a.round_key[i] = 0;
	}
	for (unsigned i = 0; i < 8; i++) {
		if (A[i] != 0xa6u) {
			return 0;
		}
	}
	return 1;
}

#endif /* LAPIS_WIFI_CRYPTO_H */
