/* cc -O2 -o /tmp/t tools/lapis_wifi_crypto_test.c && /tmp/t : lapis_wifi_crypto.h against the standards' test vectors */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "../device/xnu27-patches/lapis_touch/lapis_wifi_crypto.h"

static int failed;
static void hex(const char *want, const uint8_t *got, size_t n, const char *what)
{
	char s[256];
	for (size_t i = 0; i < n; i++) sprintf(s + 2 * i, "%02x", got[i]);
	int ok = strcmp(s, want) == 0;
	failed += !ok;
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) printf("   want %s\n   got  %s\n", want, s);
}
int main(void)
{
	uint8_t out[64];
	struct lwc_sha1 s;
	lwc_sha1_init(&s); lwc_sha1_update(&s, (const uint8_t *)"abc", 3); lwc_sha1_final(&s, out);
	hex("a9993e364706816aba3e25717850c26c9cd0d89d", out, 20, "SHA-1 abc");
	const char *m = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
	lwc_sha1_init(&s); lwc_sha1_update(&s, (const uint8_t *)m, strlen(m)); lwc_sha1_final(&s, out);
	hex("84983e441c3bd26ebaae4aa1f95129e5e54670f1", out, 20, "SHA-1 448 bits");
	uint8_t k20[20]; memset(k20, 0x0b, 20);
	lwc_hmac_sha1(k20, 20, (const uint8_t *)"Hi There", 8, NULL, 0, NULL, 0, out);
	hex("b617318655057264e28bc0b6fb378c8ef146be00", out, 20, "HMAC-SHA1 RFC 2202 #1");
	lwc_pbkdf2_psk((const uint8_t *)"password", 8, (const uint8_t *)"IEEE", 4, out);
	hex("f42c6fc52df0ebef9ebb4b90b38a5f902e83fe1b135a70e23aed762e9710a12e", out, 32, "PSK password/IEEE (802.11 J.4)");
	lwc_pbkdf2_psk((const uint8_t *)"ThisIsAPassword", 15, (const uint8_t *)"ThisIsASSID", 11, out);
	hex("0dc0d6eb90555ed6419756b9a15ec3e3209b63df707dd508d14581f8982721af", out, 32, "PSK ThisIsAPassword/ThisIsASSID");
	uint8_t key16[16]; for (int i = 0; i < 16; i++) key16[i] = (uint8_t)i;
	uint8_t blk[16]; for (int i = 0; i < 16; i++) blk[i] = (uint8_t)(i * 0x11);
	struct lwc_aes a; lwc_aes_key(&a, key16); lwc_aes_encrypt(&a, blk);
	hex("69c4e0d86a7b0430d8cdb78070b4c55a", blk, 16, "AES-128 encrypt FIPS-197 C.1");
	lwc_aes_decrypt(&a, blk);
	hex("00112233445566778899aabbccddeeff", blk, 16, "AES-128 decrypt");
	static const uint8_t wrapped[] = { 0x1F,0xA6,0x8B,0x0A,0x81,0x12,0xB4,0x47,0xAE,0xF3,0x4B,0xD8,0xFB,0x5A,0x7B,0x82,0x9D,0x3E,0x86,0x23,0x71,0xD2,0xCF,0xE5 };
	int ok = lwc_aes_unwrap(key16, wrapped, sizeof(wrapped), out);
	failed += !ok;
	hex("00112233445566778899aabbccddeeff", out, 16, ok ? "AES key unwrap RFC 3394 4.1" : "AES key unwrap (integrity FAILED)");
	/* PRF-512: IEEE 802.11 J.3.2 "prefix", key 0x0b*20, data "Hi There" */
	lwc_prf(k20, 20, "prefix", (const uint8_t *)"Hi There", 8, out, 64);
	hex("bcd4c650b30b9684951829e0d75f9d54b862175ed9f00606e17d8da35402ffee75df78c3d31e0f889f012120c0862beb67753e7439ae242edb8373698356cf5a", out, 64, "PRF-512 802.11 J.3.2");
	printf("%s\n", failed ? "SOME FAILED" : "all passed");
	return failed != 0;
}
