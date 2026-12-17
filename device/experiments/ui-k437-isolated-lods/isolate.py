"""Stage K437 by instrumenting the verified K436 diagnostic, not the renderer."""
from pathlib import Path
import sys

directory = Path(sys.argv[1])
p = directory / "lapis_content_test.m"
s = p.read_text()

def edit(old, new):
    global s
    assert s.count(old) == 1, old
    s = s.replace(old, new, 1)

edit('#include <sys/wait.h>', '#include <sys/wait.h>\n#include <sys/ucontext.h>')
mark = r'''
static volatile sig_atomic_t lod_checkpoint;
static void
lod_mark(unsigned case_id, int phase, const char *label)
{
	lod_checkpoint = phase;
	printf("LOD STEP case=%u phase=%d %s\n", case_id, phase, label);
}

static char *
lod_hex(char *out, uintptr_t value)
{
	static const char digits[] = "0123456789abcdef";
	for (int n = (int)sizeof(value) * 8 - 4; n >= 0; n -= 4)
		*out++ = digits[(value >> n) & 15];
	return out;
}

/* Only the diagnostic child installs this handler. No ObjC, allocation, or
 * stdio on the signal path. SA_RESETHAND preserves the subsequent default
 * action; return to the faulting instruction for a synchronous exception. */
static void
lod_fault(int sig, siginfo_t *info, void *opaque)
{
	char line[160];
	char *p = line;
#define FIELD(label, value) do { \
	const char *q = label; while (*q) *p++ = *q++; \
	p = lod_hex(p, (uintptr_t)(value)); \
} while (0)
	ucontext_t *ctx = opaque;
	FIELD("LOD FAULT sig=", sig);
	FIELD(" phase=", lod_checkpoint);
	FIELD(" address=", info ? (uintptr_t)info->si_addr : 0);
	FIELD(" pc=", ctx && ctx->uc_mcontext ?
	    __darwin_arm_thread_state64_get_pc(ctx->uc_mcontext->__ss) : 0);
	FIELD(" lr=", ctx && ctx->uc_mcontext ?
	    __darwin_arm_thread_state64_get_lr(ctx->uc_mcontext->__ss) : 0);
	*p++ = '\n';
	(void)write(STDERR_FILENO, line, (size_t)(p-line));
#undef FIELD
	/* User-generated delivery may not recur on return. */
	if (!info || info->si_code <= 0)
		(void)kill(getpid(), sig);
}

static int
lod_case_index(const char *mode)
{
	if (strncmp(mode, "--lod-", 6) || strlen(mode) != 8 ||
	    mode[6] < '0' || mode[6] > '9' || mode[7] < '0' || mode[7] > '9')
		return -1;
	int i = (mode[6]-'0') * 10 + mode[7]-'0';
	return i < 17 ? i : -1;
}

'''
edit('static bool\nlod_controls(id<MTLDevice> dev,id<MTLLibrary> lib)', mark + 'static bool\nlod_controls(id<MTLDevice> dev,id<MTLLibrary> lib, unsigned i)')
edit('''	bool ok=true;
	for(unsigned i=0;i<sizeof(tests)/sizeof(tests[0]);++i) @autoreleasepool {''', '''	_Static_assert(sizeof(tests)/sizeof(tests[0]) == 17, "LOD case count");
	if (i >= sizeof(tests)/sizeof(tests[0])) return false;
	@autoreleasepool {''')
start=s.index('static bool\nlod_controls')
end=s.index('\nstatic int\nrun_suite',start)
prefix,body,suffix=s[:start],s[start:end],s[end:]
s=body
edit('\tMTLTextureDescriptor *d=', '\tlod_mark(i, 2, "textures-queue-begin");\n\tMTLTextureDescriptor *d=')
edit('\tconst uint16_t known[]', '\tlod_mark(i, 3, "textures-queue-return");\n\tconst uint16_t known[]')
edit('\tfor(unsigned level=0;', '\tlod_mark(i, 4, "cpu-upload-begin");\n\tfor(unsigned level=0;')
edit('\tconst struct { NSString', '\tlod_mark(i, 5, "cpu-upload-verified");\n\tconst struct { NSString')
edit('printf("LOD CASE %s slot=%u lod=%.2f permissive=%u expected=%#x\\n",name,tests[i].slot,','printf("LOD CASE %s slot=%u lod=%.2f permissive=%u expected=%#x case=%u\\n",name,tests[i].slot,')
edit('tests[i].lod,tests[i].permissive,tests[i].expected);','tests[i].lod,tests[i].permissive,tests[i].expected,i);')
def before(statement, phase, label):
    edit('\t\t'+statement, f'\t\tlod_mark(i, {phase}, "{label}");\n\t\t'+statement)

before('id<MTLRenderPipelineState> ps=',10,'pipeline-begin')
before('id<MTLCommandBuffer> cb=',11,'pipeline-return')
before('MTLRenderPassDescriptor *pass=',12,'command-buffer-return')
before('id<MTLRenderCommandEncoder> e=',13,'attachments-set')
before('if(!ps || !e',14,'encoder-return')
edit('ok=false; continue;', 'return false;')
before('[e setRenderPipelineState:ps]',15,'pipeline-bind-begin')
before('[e setFragmentTexture:',16,'pipeline-bind-return')
before('if(tests[i].permissive)',17,'texture-bind-return')
before('if(tests[i].dynamic)',18,'sampler-bind-return')
before('[e drawPrimitives:',19,'uniform-bind-return')
before('[e endEncoding];',20,'draw-return')
edit('''		ok = (completed(cb,"LOD control") && lod_check(dst,0,16,tests[i].expected,name)) && ok;
	}
	return ok;''','''		lod_mark(i, 21, "encoding-ended");
		[cb commit];
		lod_mark(i, 22, "commit-return");
		[cb waitUntilCompleted];
		lod_mark(i, 23, "wait-return");
		if (cb.status != MTLCommandBufferStatusCompleted) {
			fprintf(stderr, "LOD GPU STATUS case=%u status=%lu\\n", i, (unsigned long)cb.status);
			return false;
		}
		uint16_t pixels[16*16*4];
		memset(pixels, 0xa5, sizeof(pixels));
		lod_mark(i, 24, "readback-begin");
		[dst getBytes:pixels bytesPerRow:16*8 fromRegion:MTLRegionMake2D(0,0,16,16) mipmapLevel:0];
		lod_mark(i, 25, "readback-return");
		const bool corner = i >= 7 && i <= 11;
		const uint16_t interior = tests[i].expected;
		const uint16_t first = corner ? interior - 0x800 : interior;
		unsigned mismatches = 0, legacy = 0;
		for (unsigned y=0; y<16; ++y) for (unsigned x=0; x<16; ++x)
			for (unsigned lane=0; lane<4; ++lane) {
				uint16_t actual = pixels[(y*16+x)*4+lane];
				uint16_t expect = interior - (corner ? ((x==0)+(y==0))*0x400 : 0);
				if (actual != expect) ++mismatches;
				if (actual != interior) ++legacy;
			}
		printf("LOD PIXELS %s first=%#x center=%#x last=%#x case=%u expected=%#x/%#x/%#x\\n",
		    name,pixels[0],pixels[(8*16+8)*4],pixels[16*16*4-4],i,first,interior,interior);
		printf("LOD ORACLE case=%u spatial_bad=%u uniform_bad=%u lanes=1024\\n",i,mismatches,legacy);
		lod_mark(i, 26, "validation-return");
		return mismatches == 0;
	}''')
s=prefix+s+suffix
edit('''		if (strcmp(mode, "--lod-controls") == 0)
			return lod_controls(device, library) ? 0 : 1;''','''		int lod_case = lod_case_index(mode);
		if (lod_case >= 0)
			return lod_controls(device, library, (unsigned)lod_case) ? 0 : 1;''')
a='const char *const modes[] = {'
i=s.index(a)+len(a); j=s.index('};',i)
modes=['--lod-%02d'%i for i in range(12,17)]+['--native-control','--rt2-bgra','--rt2-xr','--store-only','--live-draw','--live-blit','--mip-fetch','--mip-chain']+['--lod-%02d'%i for i in range(12)]
assert len(modes)==25 and len(set(modes))==25
s=s[:i]+', '.join('"'+m+'"' for m in modes)+', NULL'+s[j:]
edit('for (unsigned j = 0; j < 240; ++j)', 'const unsigned tries = lod_case_index(modes[i]) >= 0 ? 80 : 240;\n\t\t\tfor (unsigned j = 0; j < tries; ++j)')
edit('argc != 2 || (strcmp(argv[1], "--store-only")', 'argc != 2 || (lod_case_index(argv[1]) < 0 && strcmp(argv[1], "--store-only")')
edit(' && strcmp(argv[1], "--lod-controls")','')
edit('\tsetenv("LAPIS_CONTENT_TEST"', '''	int lod_case = lod_case_index(argv[1]);
	if (lod_case >= 0) {
		struct sigaction sa = {0};
		sa.sa_sigaction = lod_fault;
		sa.sa_flags = SA_SIGINFO | SA_RESETHAND;
		sigemptyset(&sa.sa_mask);
		if (sigaction(SIGSEGV, &sa, NULL) || sigaction(SIGBUS, &sa, NULL)) {
			perror("LOD signal setup");
			return 2;
		}
		lod_mark((unsigned)lod_case, 1, "suite-initialization-begin");
	}
	setenv("LAPIS_CONTENT_TEST"''')
p.write_text(s)
