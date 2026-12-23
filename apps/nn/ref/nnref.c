/* nnref.c MODEL.tmdl INPUT.raw OUT.ref: a TinyMaix INT8 model run on the PC as nn.mod runs it on the Colour Maximite
   2, for the reference its outputs are checked against (apps/nn/make.py --ref builds it with the PC's gcc, TinyMaix's
   plain C layers, and runs it). INPUT.raw is the input's bytes, 0 to 255, in the model's order; each is made 0 to 1 as
   BASIC's MATH SCALE x(), 1/255, x() makes it, and quantised as USER RUN does. The outputs are written to OUT.ref as
   little-endian doubles, as USER READ ..., DOUBLE reads them, and the five largest are printed. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "tinymaix.h"

uint32_t nn_micros(void) { return (uint32_t)(clock() * 1000000.0 / CLOCKS_PER_SEC); }

static void *readfile(const char *name, long *n) {
    FILE *f = fopen(name, "rb");
    void *b;
    if(f == NULL) { perror(name); exit(1); }
    fseek(f, 0, SEEK_END);
    *n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = aligned_alloc(8, (*n + 7) / 8 * 8);
    if(fread(b, 1, *n, f) != (size_t)*n) { perror(name); exit(1); }
    fclose(f);
    return b;
}

int main(int argc, char **argv) {
    tm_mdl_t mdl;
    tm_mat_t in, outs[1];
    tml_head_t *l0, *outh = NULL;
    long nm, ni;
    uint8_t *bin, *pic, *lb;
    double *y, s, zp, q;
    int i, j, nin, nout, res, top[5];
    FILE *f;
    if(argc != 4) { fprintf(stderr, "nnref MODEL.tmdl INPUT.raw OUT.ref\n"); return 2; }
    bin = readfile(argv[1], &nm);
    pic = readfile(argv[2], &ni);
    memset(&mdl, 0, sizeof(mdl));
    res = tm_load(&mdl, bin, NULL, NULL, &in);
    if(res != TM_OK) { fprintf(stderr, "tm_load: %d\n", res); return 1; }
    lb = mdl.b->layers_body;
    for(i = 0; i < mdl.b->layer_cnt; i++) {
        tml_head_t *h = (tml_head_t *)lb;
        if(h->is_out) outh = h;
        lb += h->size;
    }
    nin = mdl.b->in_dims[1] * mdl.b->in_dims[2] * mdl.b->in_dims[3];
    nout = outh->out_dims[1] * outh->out_dims[2] * outh->out_dims[3];
    if(ni != nin) { fprintf(stderr, "%s: %ld bytes, the model takes %d\n", argv[2], ni, nin); return 1; }
    l0 = (tml_head_t *)mdl.b->layers_body;
    s = l0->in_s;
    zp = l0->in_zp;
    for(i = 0; i < nin; i++) {
        double x = pic[i] * (1.0 / 255.0);
        q = round(x / s + zp);
        in.data[i] = (mtype_t)(q < -128 ? -128 : q > 127 ? 127 : q);
    }
    res = tm_run(&mdl, &in, outs);
    if(res != TM_OK) { fprintf(stderr, "tm_run: %d\n", res); return 1; }
    y = malloc(nout * sizeof(double));
    for(i = 0; i < nout; i++)
        y[i] = mdl.b->out_deq ? outs[0].dataf[i] : (double)outh->out_s * ((double)outs[0].data[i] - (double)outh->out_zp);
    f = fopen(argv[3], "wb");
    fwrite(y, sizeof(double), nout, f);
    fclose(f);
    for(j = 0; j < 5 && j < nout; j++) {
        top[j] = -1;
        for(i = 0; i < nout; i++) {
            int seen = 0;
            for(int k = 0; k < j; k++) seen |= top[k] == i;
            if(!seen && (top[j] < 0 || y[i] > y[top[j]])) top[j] = i;
        }
    }
    printf("%s on %s: in %dx%dx%d, %d outputs; top", argv[1], argv[2], mdl.b->in_dims[2], mdl.b->in_dims[1],
           mdl.b->in_dims[3], nout);
    for(j = 0; j < 5 && j < nout; j++) printf(" %d (%.4f)", top[j], y[top[j]]);
    printf("\n");
    return 0;
}
