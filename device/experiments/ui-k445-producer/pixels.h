/* Active variant only: native CPU transfers may flush/complete batches. */
#ifdef K445_READBACK
static unsigned k445_snapshots, k445_misc;
static void
k445_pixels(const hakios_metal_texture *t,unsigned level,unsigned op,const char *role,
            const struct draw *rect,int summary)
{
	if (!t || !t->t || level>=t->levels || k445_snapshots>=32 ||
	    (t->format!=115 && t->format!=552 && t->format!=553 &&
	     t->format!=80 && t->format!=70 && t->format!=55)) return;
	unsigned w=t->width>>level,h=t->height>>level;
	if (!w) w=1;
	if (!h) h=1;
	unsigned x0=0,y0=0,rw=w,rh=h;
	if (rect && rect->has_scissor) {
		x0=rect->scissor[0]; y0=rect->scissor[1];
		if (x0>=w || y0>=h) return;
		rw=rect->scissor[2]<w-x0?rect->scissor[2]:w-x0;
		rh=rect->scissor[3]<h-y0?rect->scissor[3]:h-y0;
	}
	if (!rw || !rh || rw>4096 || (t->bpp!=4 && t->bpp!=8)) return;
	const bool full=(uint64_t)rw*rh<=262144;
	const unsigned passes=full?1:(rh<7?rh:7);
	const unsigned rows=full?rh:1;
	uint8_t *pixels=malloc((size_t)rw*rows*t->bpp);
	if (!pixels) return;
	++k445_snapshots;
	k445_texture(t,op,role,0,level);
	unsigned count=0,any=0,color=0,alpha=0,failures=0,tag=2166136261u;
	const bool has_alpha=t->format!=55;
	const unsigned bytes=t->bpp;
	for (unsigned pass=0;pass<passes;++pass) {
		const unsigned y=y0+(full||passes==1?0:(uint64_t)(rh-1)*pass/(passes-1));
		int result=lapis_gpu_tex_read_level(t->device->gpu,t->t,level,x0,y,rw,rows,pixels,(size_t)rw*bytes);
		if (result) { ++failures; continue; }
		for (unsigned i=0;i<rw*rows;++i) {
			const uint8_t *p=pixels+(size_t)i*bytes;
			bool c=false,a=false;
			for (unsigned k=0;k<bytes;++k) tag=(tag^p[k])*16777619u;
			if (bytes==8) {
				uint16_t v[4]; memcpy(v,p,8);
				unsigned mask=t->format==115?0x7fff:0xffff;
				c=((v[0]|v[1]|v[2])&mask)!=0; a=(v[3]&mask)!=0;
			} else if (has_alpha) {
				c=(p[0]|p[1]|p[2])!=0; a=p[3]!=0;
			} else {
				uint32_t v; memcpy(&v,p,4);
				c=(v&0x7fffffff)!=0;
			}
			++count; any+=c||a; color+=c; alpha+=a;
		}
		unsigned sy=full?(rows-1)/2:0;
		/* Two-dimensional representative grid, each byte/word retained. */
		for (unsigned j=0;j<5;++j) {
			unsigned sx=(uint64_t)(rw-1)*j/4;
			const uint8_t *p=pixels+((size_t)sy*rw+sx)*bytes;
			if (bytes==8) {
				uint16_t v[4]; memcpy(v,p,8);
				fprintf(stderr,"K445 PX c=%llu op=%u role=%s mip=%u xy=%u,%u raw=%04x/%04x/%04x/%04x\n",
				        (unsigned long long)content_commit,op,role,level,x0+sx,y+sy,v[0],v[1],v[2],v[3]);
			} else {
				fprintf(stderr,"K445 PX c=%llu op=%u role=%s mip=%u xy=%u,%u raw=%02x/%02x/%02x/%02x\n",
				        (unsigned long long)content_commit,op,role,level,x0+sx,y+sy,p[0],p[1],p[2],p[3]);
			}
		}
		if (full) {
			for (unsigned gy=0;gy<5;++gy) for (unsigned gx=0;gx<5;++gx) {
				unsigned sy=(uint64_t)(rh-1)*gy/4,sx=(uint64_t)(rw-1)*gx/4;
				const uint8_t *p=pixels+((size_t)sy*rw+sx)*bytes;
				if (bytes==8) {
					uint16_t v[4];memcpy(v,p,8);
					fprintf(stderr,"K445 PX c=%llu op=%u role=%s mip=%u xy=%u,%u raw=%04x/%04x/%04x/%04x\n",
					        (unsigned long long)content_commit,op,role,level,x0+sx,y0+sy,v[0],v[1],v[2],v[3]);
				} else fprintf(stderr,"K445 PX c=%llu op=%u role=%s mip=%u xy=%u,%u raw=%02x/%02x/%02x/%02x\n",
				        (unsigned long long)content_commit,op,role,level,x0+sx,y0+sy,p[0],p[1],p[2],p[3]);
			}
		}
	}
	free(pixels);
	fprintf(stderr,"K445 PIX c=%llu op=%u role=%s mip=%u fmt=%u extent=%ux%u rect=%u,%u,%u,%u full=%u sampled=%u nz=%u color=%u alpha=%d errors=%u tag=%08x\n",
	        (unsigned long long)content_commit,op,role,level,t->format,w,h,x0,y0,rw,rh,full,count,any,color,
	        has_alpha?(int)alpha:-1,failures,tag);
	if (summary>=0)
		fprintf(stderr,"K439R %02d pix c=%llu op=%u role=%s m=%u n=%u nz=%u a=%d e=%u full=%u\n",
		        summary,(unsigned long long)content_commit,op,role,level,count,any,has_alpha?(int)alpha:-1,failures,full);
}
#endif
