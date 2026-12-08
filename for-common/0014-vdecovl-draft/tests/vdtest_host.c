/* scratch: vdec on a file, a digest of every picture and piece, in the order they come */
#include <stdio.h>
#include <stdlib.h>
#include "vdec.h"
static long rd(void *u, long pos, unsigned char *b, long n) { FILE *f = u; if (fseek(f, pos, SEEK_SET)) return -1; return (long)fread(b, 1, (size_t)n, f); }
static unsigned long fnv(unsigned long h, const unsigned char *p, long n) { while (n--) h = (h ^ *p++) * 16777619UL; return h & 0xffffffffUL; }
int main(int c, char **v)
{
	FILE *f = fopen(v[1], "rb"); char err[120]; VDEC_INFO in; VDEC_OUT o; long np = 0, ns = 0; int r; FILE *py = getenv("VDUMP") ? fopen("pic.yuv", "wb") : 0, *ps = getenv("VDUMP") ? fopen("snd.raw", "wb") : 0;
	fseek(f, 0, SEEK_END); long size = ftell(f);
	VDEC *d = vdec_open(rd, f, size, VDEC_PICTURES | VDEC_SOUND | (c > 2 && v[2][0] == 'f' ? VDEC_FAST : 0), &in, err, sizeof(err));
	if (!d) { printf("refused: %s\n", err); return 1; }
	printf("%dx%d %ld/100 fps, %ld ms, sound %ld Hz x%d\n", in.w, in.h, in.fps_x100, in.length_ms, in.rate, in.channels);
	while ((r = vdec_next(d, &o, err, sizeof(err))) > 0) {
		unsigned long h = 2166136261UL; int y;
		if (o.kind == VDEC_PICTURE) {
			for (y = 0; y < in.h; y++) h = fnv(h, o.plane[0] + y * o.lines[0], in.w);
			for (y = 0; y < in.h / 2; y++) { h = fnv(h, o.plane[1] + y * o.lines[1], in.w / 2); h = fnv(h, o.plane[2] + y * o.lines[2], in.w / 2); }
			printf("P %ld %08lx\n", o.ms, h); np++;
			if (py) { for (y = 0; y < in.h; y++) fwrite(o.plane[0] + y * o.lines[0], 1, in.w, py); for (y = 0; y < in.h / 2; y++) fwrite(o.plane[1] + y * o.lines[1], 1, in.w / 2, py); for (y = 0; y < in.h / 2; y++) fwrite(o.plane[2] + y * o.lines[2], 1, in.w / 2, py); }
		} else { h = fnv(h, (const unsigned char *)o.pcm, o.frames * in.channels * 2); printf("S %ld %ld %08lx\n", o.ms, o.frames, h); ns++; if (ps) fwrite(o.pcm, 2, o.frames * in.channels, ps); }
	}
	if (r < 0) printf("failed: %s\n", err);
	printf("%ld pictures, %ld pieces\n", np, ns);
	vdec_close(d);
	return 0;
}
