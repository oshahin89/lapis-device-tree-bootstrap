/* Shared passive focus and optional pixel observer. No production fallback. */
extern void lapis_k445_tex_log(struct lapis_gpu *,const struct lapis_gpu_tex *,unsigned,
                              uint64_t,unsigned,const char *,unsigned);
static uint64_t k445_commit;
static const void *k445_resource;
static unsigned k445_producer,k445_blur,k445_xr,k445_last_xr,k445_end;
static bool k445_trace[256],k445_dependency[256];

static const void *
k445_res(const hakios_metal_texture *t)
{
	return t && t->t ? lapis_content_resource(t->t) : NULL;
}

static bool
k445_writes(const struct op *o,const void *res,bool mip0)
{
	if (!res) return false;
	if (o->kind==OP_BLIT) return k445_res(o->tb)==res && (!mip0 || o->rect[5]==0);
	if (o->kind==OP_MIPMAPS) return !mip0 && k445_res(o->ta)==res;
	if (!o->draw) return false;
	const struct draw *d=o->draw;
	for (unsigned i=0;i<8;++i) {
		const hakios_metal_texture *t=i?d->more[i-1]:d->target;
		if (k445_res(t)==res && (!mip0 || d->levels[i]==0))
			return true;
	}
	return false;
}

static bool
k445_reads(const struct op *o,const void *res)
{
	if (!res) return false;
	if (o->kind==OP_BLIT || o->kind==OP_MIPMAPS) return k445_res(o->ta)==res;
	if (!o->draw) return false;
	for (unsigned i=0;i<62;++i)
		if (k445_res(o->draw->texs[i])==res) return true;
	return false;
}

static void
k445_name(const struct op *o,char name[128])
{
	if (o->kind==OP_DRAW && o->draw && o->draw->render)
		lapis_gpu_render_describe(o->draw->render,name,128);
	else snprintf(name,128,"kind-%u",o->kind);
}

/* Select before execution. The metadata is a resource-level dependency
 * candidate graph; actual sampled views/levels are witnessed at draw. */
static void
k445_plan(const hakios_metal_cb *cb)
{
	static unsigned missed;
	if (k445_commit || content_test || content_commit<125000000) return;
	for (unsigned i=1; i<cb->num_ops && i<256; ++i) {
		const struct op *o=&cb->ops[i];
		const struct draw *d=o->draw;
		if (!d || o->kind!=OP_DRAW || d->levels[0]!=1 || d->target->format!=115) continue;
		char name[128]; k445_name(o,name);
		if (!strstr(name,"+variable_blur_downsample_frag_lph(")) continue;
		const void *res=k445_res(d->target);
		if (!res || k445_res(d->texs[34])!=res || d->target->view_parent ||
		    !d->texs[34] || d->texs[34]->view_parent) continue;
		unsigned producer=i;
		while (producer && !k445_writes(&cb->ops[producer-1],res,true)) --producer;
		if (!producer) {
			if (missed++<4) fprintf(stderr,"K445 MISS c=%llu blur=%u no-in-command-mip0-writer\n",
			    (unsigned long long)content_commit,i);
			continue;
		}
		--producer;
		unsigned xr=i+1;
		for (;xr<cb->num_ops && xr<256;++xr) {
			const struct draw *consumer=cb->ops[xr].draw;
			if (consumer && cb->ops[xr].kind==OP_DRAW && consumer->target->surface &&
			    (consumer->target->format==552 || consumer->target->format==553) &&
			    k445_reads(&cb->ops[xr],res)) break;
		}
		if (xr>=cb->num_ops || xr>=256 || xr-producer>36) continue;
		k445_commit=content_commit;
		k445_resource=res;
		k445_producer=producer; k445_blur=i; k445_xr=xr;
		k445_last_xr=xr;
		for (unsigned j=xr+1;j<cb->num_ops && j<256 && j<=xr+8;++j) {
			const struct draw *next=cb->ops[j].draw;
			if (next && cb->ops[j].kind==OP_DRAW && next->target->surface &&
			    (next->target->format==552 || next->target->format==553) &&
			    k445_reads(&cb->ops[j],res))
				k445_last_xr=j;
		}
		k445_end=(k445_last_xr+2<cb->num_ops && k445_last_xr+2<256)?k445_last_xr+2:k445_last_xr;
		unsigned first=producer>20?producer-20:0;
		for (unsigned j=first;j<=k445_end;++j) k445_trace[j]=true;
		k445_dependency[producer]=true;
		unsigned dependencies=0;
		for (unsigned j=producer;j>0 && dependencies<4;--j) {
			if (!k445_dependency[j]) continue;
			const struct op *consumer=&cb->ops[j];
			for (unsigned p=j;p>0 && dependencies<4;--p) {
				const struct op *writer=&cb->ops[p-1];
				bool edge=false;
				if (writer->draw)
					for (unsigned a=0;a<8;++a) {
						const hakios_metal_texture *t=a?writer->draw->more[a-1]:writer->draw->target;
						if (k445_reads(consumer,k445_res(t))) edge=true;
					}
				else if (writer->kind==OP_BLIT) edge=k445_reads(consumer,k445_res(writer->tb));
				else if (writer->kind==OP_MIPMAPS) edge=k445_reads(consumer,k445_res(writer->ta));
				if (edge && !k445_dependency[p-1]) {
					k445_dependency[p-1]=true;
					k445_trace[p-1]=true;
					++dependencies;
					fprintf(stderr,"K445 DEP c=%llu candidate_writer=%u consumer=%u resource-level\n",
					        (unsigned long long)k445_commit,p-1,j);
				}
			}
		}
		fprintf(stderr,"K439R 08 K445 focus c=%llu producer=%u blur=%u xr=%u end=%u\n",
		        (unsigned long long)k445_commit,producer,i,xr,k445_end);
		fprintf(stderr,"K445 FOCUS c=%llu res=%p ops=%u producer=%u blur=%u xr=%u first=%u last_xr=%u\n",
		        (unsigned long long)k445_commit,res,cb->num_ops,producer,i,xr,first,k445_last_xr);
		return;
	}
}

static void
k445_texture(const hakios_metal_texture *t,unsigned op,const char *role,unsigned slot,unsigned level)
{
	if (!t || !t->t) return;
	fprintf(stderr,"K445 OBJ c=%llu op=%u role=%s slot=%u obj=%p res=%p sid=%u fmt=%u extent=%ux%u levels=%u layercount=%u pitch=%u shadow=%u backing=%u relative_mip=%u\n",
	        (unsigned long long)content_commit,op,role,slot,(const void *)t,k445_res(t),t->surface,
	        t->format,t->width,t->height,t->levels,t->depth?t->depth:1,t->pitch,
	        t->backing_surface!=NULL,t->backing!=NULL,level);
	lapis_k445_tex_log(t->device->gpu,t->t,level,content_commit,op,role,slot);
}

static void
k445_draw_metadata(const struct draw *d,unsigned index)
{
	fprintf(stderr,"K445 STATE c=%llu op=%u clear=%02x load_dc=%02x store_dc=%02x fetch=%02x vertices=%u start=%u instances=%u scissor=%u,%u,%u,%u viewport=%g,%g,%g,%g\n",
	        (unsigned long long)content_commit,index,d->clear,d->dontcare_load,d->dontcare_store,
	        lapis_content_fbfetch(d->render),d->args.count,d->args.start,d->args.instances,
	        d->scissor[0],d->scissor[1],d->scissor[2],d->scissor[3],
	        d->viewport[0],d->viewport[1],d->viewport[2],d->viewport[3]);
	for (unsigned i=0;i<8;++i) {
		const hakios_metal_texture *t=i?d->more[i-1]:d->target;
		if (!t) continue;
		k445_texture(t,index,"rt",i,d->levels[i]);
		const double *color=i?d->more_clear[i-1]:d->clear_color;
		fprintf(stderr,"K445 RTSTATE c=%llu op=%u slot=%u clear=%g,%g,%g,%g\n",
		        (unsigned long long)content_commit,index,i,color[0],color[1],color[2],color[3]);
	}
	unsigned n=0;
	for (unsigned i=0;i<62;++i) {
		if (!d->texs[i]) continue;
		if (n++<16)
			k445_texture(d->texs[i],index,i<31?"vs":"fs",i%31,0);
	}
	if (n>16) fprintf(stderr,"K445 OMIT inputs=%u op=%u\n",n-16,index);
	/* Descriptor bindings shown as view base; selected lod comes from shader/UBO. */
	if (index==k445_producer || index==k445_xr || k445_dependency[index]) {
		unsigned seen=0;
		for (unsigned i=0;i<62 && seen<6;++i) {
			hakios_metal_buffer *b=d->bufs[i];
			if (!b || !b->map) continue;
			uint64_t off=i<31?d->args.voffs[i]:d->args.foffs[i-31];
			if (off>b->length || b->length-off<4) continue;
			seen++;
			for (unsigned j=0;j<16 && b->length-off-j>=4;j+=4) {
				uint32_t word;
				memcpy(&word,(const uint8_t *)b->map+off+j,4);
				fprintf(stderr,"K445 BUF c=%llu op=%u slot=%u off=%llu word=%08x\n",
				        (unsigned long long)content_commit,index,i,(unsigned long long)(off+j),word);
				if (b->length-off<j+8) break;
			}
		}
	}
}
