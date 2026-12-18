#include "k444_spatial.h"

static volatile sig_atomic_t lod_checkpoint;
static void
chain_phase(int phase)
{
	lod_checkpoint = phase;
	printf("K444 CHAIN phase=%d\n",phase);
}

static bool
spatial_pixels(id<MTLTexture> t, unsigned mip, unsigned width, const uint16_t *expected,
    const uint16_t *interior, uint16_t outer, bool partial, bool discard, const char *label)
{
	uint16_t words[32*32*4];
	memset(words, 0xa5, sizeof(words));
	[t getBytes:words bytesPerRow:width*8 fromRegion:MTLRegionMake2D(0,0,width,width) mipmapLevel:mip];
	unsigned tested=0,bad=0,inside_count=0,inside_bad=0,border_count=0,border_bad=0;
	for (unsigned y=0;y<width;++y) for (unsigned x=0;x<width;++x) {
		bool written=!partial || (x>=2 && x<6 && y>=2 && y<6);
		if (!written && discard) continue;
		unsigned i=y*width+x;
		uint16_t want=written?expected[i]:outer;
		for (unsigned c=0;c<4;++c) {
			++tested;
			bool wrong=words[i*4+c]!=want;
			bad+=wrong;
			if (interior && interior[i]) { ++inside_count; inside_bad+=wrong; }
			else { ++border_count; border_bad+=wrong; }
			if (wrong && bad==1)
				printf("K444 PIX FIRST %s x=%u y=%u lane=%u actual=%04x expected=%04x\n",label,x,y,c,words[i*4+c],want);
		}
	}
	printf("K444 PIX %s mip=%u center=%04x corner=%04x tested=%u bad=%u interior=%u/%u boundary=%u/%u\n",
	    label,mip,words[(width/2*width+width/2)*4],words[0],tested,bad,inside_bad,inside_count,border_bad,border_count);
	return tested && !bad;
}

static const uint16_t *const zero_expected[] = {k444_zero_0,k444_zero_1,k444_zero_2,k444_zero_3};
static const uint16_t *const edge_expected[] = {k444_edge_0,k444_edge_1,k444_edge_2,k444_edge_3};
static const uint16_t *const interior_expected[] = {k444_interior_0,k444_interior_1,k444_interior_2,k444_interior_3};
