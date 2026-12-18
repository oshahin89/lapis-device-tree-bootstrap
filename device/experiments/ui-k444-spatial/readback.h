/* Only compiled into the independently identified readback image. */
static uint64_t k444_commit;
static const void *k444_resource;
static unsigned k444_blurs;
static bool k444_glass;

static void
k444_sample(const char *role, const hakios_metal_texture *t, unsigned level)
{
	if (!t || level >= t->levels || t->bpp != 8) return;
	unsigned w=t->width>>level, h=t->height>>level;
	if (!w) w=1;
	if (!h) h=1;
	const bool full=(uint64_t)w*h<=2048;
	for (unsigned tile=0;tile<(full?1:2);++tile) {
		unsigned tw=full?w:(w<4?w:4), th=full?h:(h<4?h:4);
		unsigned x=tile?(w-tw)/2:0, y=tile?(h-th)/2:0;
		unsigned words=tw*th*4;
		uint16_t *pixels=malloc(words*sizeof(*pixels));
		if (!pixels) return;
		int result=lapis_gpu_tex_read_level(t->device->gpu,t->t,level,x,y,tw,th,pixels,tw*8);
		uint32_t tag=2166136261u;
		if (!result)
			for (unsigned i=0;i<words;++i) tag=(tag^pixels[i])*16777619u;
		fprintf(stderr,"K444 RB c=%llu op=%u role=%s res=%p sid=%u fmt=%u mip=%u extent=%ux%u rect=%u,%u,%u,%u rc=%d tag=%08x\n",
		        (unsigned long long)content_commit,content_index,role,lapis_content_resource(t->t),t->surface,
		        t->format,level,w,h,x,y,tw,th,result,result?0:tag);
		if (!result) {
			for (unsigned i=0;i<words;i+=16) {
				char line[128];
				int len=snprintf(line,sizeof(line),"K444 RW %s %u %u",role,tile,i);
				for (unsigned j=i;j<words && j<i+16;++j)
					len+=snprintf(line+len,sizeof(line)-len," %04x",pixels[j]);
				fprintf(stderr,"%s\n",line);
			}
		}
		free(pixels);
	}
}

/* Choose one post-gesture command, only the observed adjacent-mip
 * same full-range resource chain. Preserve normal draw decisions. */
static unsigned
k444_before_draw(const struct draw *d)
{
	if (!content_commit || content_commit<125000000 || !d->target || !d->render ||
	    (d->dontcare_store&1) || (k444_commit && k444_commit!=content_commit))
		return 0;
	char name[128];
	lapis_gpu_render_describe(d->render,name,sizeof(name));
	const hakios_metal_texture *src=d->texs[34];
	if (!src || !src->t) return 0;
	const void *res=lapis_content_resource(src->t);
	if (strstr(name,"+variable_blur_downsample_frag_lph(") && k444_blurs<5 &&
	    src->format==115 && d->target->format==115 && !src->view_parent && !d->target->view_parent &&
	    res==lapis_content_resource(d->target->t) && src->levels==d->target->levels) {
		hakios_metal_buffer *ubo=d->bufs[32];
		uint64_t off=d->args.foffs[1];
		if (!ubo || !ubo->map || off>ubo->length || ubo->length-off<4) return 0;
		float lod;
		memcpy(&lod,(uint8_t *)ubo->map+off,4);
		unsigned dst=d->levels[0];
		if (!dst || dst>=src->levels || lod!=(float)(dst-1)) return 0;
		if (!k444_commit) {
			if (dst!=1) return 0;
			k444_commit=content_commit;
			k444_resource=res;
		}
		if (res!=k444_resource || dst!=k444_blurs+1) return 0;
		++k444_blurs;
		fprintf(stderr,"K444 RB SELECT c=%llu op=%u lod=%g dest=%u\n",(unsigned long long)content_commit,content_index,lod,dst);
		unsigned bytes=(ubo->length-off<32)?(unsigned)(ubo->length-off):32;
		for (unsigned i=0;i+4<=bytes;i+=4) {
			uint32_t bits;
			memcpy(&bits,(uint8_t *)ubo->map+off+i,4);
			fprintf(stderr,"K444 RB UBO c=%llu op=%u offset=%u bits=%08x\n",(unsigned long long)content_commit,content_index,i,bits);
		}
		k444_sample("blur-source",src,dst-1);
		return 1;
	}
	if (k444_commit && k444_blurs && !k444_glass &&
	    strstr(name,"+glass_background_cr_lph(") && res==k444_resource && d->target->format==552) {
		k444_glass=true;
		k444_sample("glass-source-base",src,0);
		k444_sample("glass-source-last",src,k444_blurs);
		return 2;
	}
	return 0;
}
