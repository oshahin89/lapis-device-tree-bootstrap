#!/usr/bin/env python3
"""Stage focused passive/active capture over K443's validated native core."""
from pathlib import Path
import sys

out=Path(sys.argv[1])
d=Path(__file__).resolve().parent
base=Path("artifacts/.gpu-k443-native-views.5xxIxE")
s=(base/"lapis_hakios_metal.c").read_text()


def edit(a,b):
    global s
    if s.count(a)!=1:
        raise ValueError(f"Unexpected K443 context {a!r}")
    s=s.replace(a,b)


edit("hakios_metal_texture *view_parent; /* preserve ownership/accounting while a view is alive */",
     "hakios_metal_texture *view_parent; /* preserve ownership/accounting while a view is alive */\n\tunsigned k445_base_level,k445_base_layer;")
edit("v->view_parent = texture_ref(t);","v->view_parent = texture_ref(t);\n\tv->k445_base_level=t->k445_base_level+bl;\n\tv->k445_base_layer=t->k445_base_layer+bs;")
edit("static void content_end(void) { content_commit = 0; }",
     (d/"focus.h").read_text().replace("d->levels[i]==0","d->levels[i]+t->k445_base_level==0 && !t->k445_base_layer").replace("o->rect[5]==0","o->rect[5]+o->tb->k445_base_level==0 && !o->tb->k445_base_layer")+
     "\n"+(d/"pixels.h").read_text()+'''
static void
k445_before_op(const struct op *o,unsigned index)
{
	if (!k445_commit || content_commit!=k445_commit || index>=256 || !k445_trace[index]) return;
	char name[128]; k445_name(o,name);
	fprintf(stderr,"K445 OP c=%llu op=%u kind=%u shader=%s dependency=%u\\n",
	        (unsigned long long)content_commit,index,o->kind,name,k445_dependency[index]);
	if (o->draw) k445_draw_metadata(o->draw,index);
	else if (o->kind==OP_BLIT) {
		k445_texture(o->ta,index,"blit-src",0,o->rect[0]);
		k445_texture(o->tb,index,"blit-dst",0,o->rect[5]);
		fprintf(stderr,"K445 BLIT op=%u src=%u,%u,%u,%u dst=%u,%u\\n",index,o->rect[1],
		        o->rect[2],o->rect[3],o->rect[4],o->rect[6],o->rect[7]);
	} else if (o->kind==OP_MIPMAPS) k445_texture(o->ta,index,"gen-mips",0,0);
	else if (o->kind==OP_COPY || o->kind==OP_FILL)
		fprintf(stderr,"K445 BUFFER op=%u kind=%u src=%p dst=%p off=%llu/%llu bytes=%llu\\n",
		        index,o->kind,(void *)o->a,(void *)o->b,(unsigned long long)o->a_off,
		        (unsigned long long)o->b_off,(unsigned long long)o->length);
	if (index==k445_producer || index==k445_xr)
		fprintf(stderr,"K439R %02u K445 op=%u shader=%.65s\\n",index==k445_producer?9:10,index,name);
#ifdef K445_READBACK
	const struct draw *d=o->draw;
	if (d && (index==k445_producer || k445_dependency[index])) {
		unsigned seen=0;
		for (unsigned i=31;i<62 && seen<(index==k445_producer?3:1);++i) if (d->texs[i]) {
			k445_pixels(d->texs[i],0,index,"producer-input-base",NULL,k445_misc<5?16+k445_misc++:-1);
			seen++;
		}
		if (index==k445_producer) k445_pixels(d->target,d->levels[0],index,"producer-before",d,11);
	}
	if (d && index>=k445_blur && index<k445_xr && d->target &&
	    k445_res(d->target)==k445_resource && d->levels[0]>0 &&
	    d->levels[0]<=5 && k445_res(d->texs[34])==k445_resource)
		k445_pixels(d->texs[34],d->levels[0]-1,index,"blur-input",NULL,index==k445_blur?13:-1);
	if (d && (index==k445_xr || index==k445_last_xr)) {
		k445_pixels(d->target,d->levels[0],index,"XR-before",d,index==k445_xr?15:-1);
		for (unsigned i=31;i<62 && index==k445_xr;++i) if (k445_res(d->texs[i])==k445_resource) {
			k445_pixels(d->texs[i],0,index,"glass-input-base",NULL,-1);
			k445_pixels(d->texs[i],d->texs[i]->levels-1,index,"glass-input-last",NULL,-1);
			break;
		}
	}
	if (o->kind==OP_BLIT && k445_dependency[index])
		k445_pixels(o->ta,o->rect[0],index,"blit-source",NULL,-1);
#endif
}

static void
k445_after_op(const struct op *o,unsigned index)
{
	if (!k445_commit || content_commit!=k445_commit || index>=256 || !k445_trace[index]) return;
	const struct draw *d=o->draw;
	if (d && d->target)
		k445_texture(d->target,index,"rt-after",0,d->levels[0]);
#ifdef K445_READBACK
	if (d && !(d->dontcare_store&1)) {
		if (index==k445_producer || k445_dependency[index])
			k445_pixels(d->target,d->levels[0],index,"producer-after",d,index==k445_producer?12:-1);
		if (index>=k445_blur && index<k445_xr && k445_res(d->target)==k445_resource &&
		    d->levels[0]>0 && d->levels[0]<=5 && k445_res(d->texs[34])==k445_resource)
			k445_pixels(d->target,d->levels[0],index,"blur-output",NULL,index==k445_blur?14:-1);
		if (index==k445_xr || index==k445_last_xr)
			k445_pixels(d->target,d->levels[0],index,"XR-after",d,index==k445_xr?23:24);
	}
	if (o->kind==OP_BLIT && (index==k445_producer || k445_dependency[index]))
		k445_pixels(o->tb,o->rect[5],index,"blit-dest",NULL,index==k445_producer?12:-1);
#endif
}

static void content_end(void) { content_commit = 0; }
''')
# Forward declarations because the commit loop precedes the struct draw definition.
edit("static void content_op(const hakios_metal_cb *cb, const struct op *o, unsigned index);",
     """static void content_op(const hakios_metal_cb *cb, const struct op *o, unsigned index);
static void k445_before_op(const struct op *o,unsigned index);
static void k445_after_op(const struct op *o,unsigned index);""")
edit("content_op(cb, o, i);","content_op(cb, o, i);\n\t\t\t\tk445_before_op(o,i);")
edit("int64_t elapsed = now_ns() - op_start;","if (cb->content_trace && !cb->failed) k445_after_op(o,i);\n\t\t\tint64_t elapsed = now_ns() - op_start;")
edit("content_commit = cb->target_commit_us;\n\t\t\treturn true;","content_commit = cb->target_commit_us;\n\t\t\tk445_plan(cb);\n\t\t\treturn true;")
if "--readback" in sys.argv[2:]:
    s="#define K445_READBACK 1\n"+s
(out/"lapis_hakios_metal.c").write_text(s)

test=(Path("artifacts/.gpu-k444-spatial.6XiBiq")/"lapis_content_test.m").read_text()
start=test.index("static int\nboot_isolated(void)")
end=test.index("\nint\nmain(",start)
marker="K445 readback" if "--readback" in sys.argv[2:] else "K445 passive"
test=test[:start]+f'''static int
boot_isolated(void)
{{
	puts("K439R 31 {marker} producer focus, no automatic synthetic tests");
	return 0;
}}
'''+test[end:]
(out/"lapis_content_test.m").write_text(test)
