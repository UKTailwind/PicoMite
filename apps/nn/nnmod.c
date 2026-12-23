/* nnmod.c: nn.mod, the module that runs neural networks trained on a PC: TinyMaix's INT8 models (.tmdl files), on the
   Colour Maximite 2 (docs/Neural_Net_Plan.md, layer 3). Built by apps/nn/make.py. It is the NN command's module
   (A:/nn/nn.mod: the firmware loads it with the heap the model needs, User.c's cmd_nn), and a USER module as well
   (USER LOAD "A:/nn/nn", then USER in place of NN, MODEL for OPEN and FREE for CLOSE, and USER(TIME)).

     NN OPEN file$                   the model read into the module's memory (any model before it let go)
     NN INFO w, h, c, n              its input's width, height and channels, and its number of outputs
     NN RUN in(), out()              in(): the input, w * h * c floating point numbers in the model's order (the channel
                                     first, then x, then y: DIM in(c - 1, w - 1, h - 1) holds them so), on the scale the
                                     model was trained on (0 to 1 for a picture, usually); out(): n floating point
                                     numbers, the outputs
     NN RUN SCREEN x, y, w, h, out() the input from an area of the screen, scaled to the model's size: its red, green
                                     and blue (a model of 3 channels) or its brightness (1 channel), 0 to 1
     NN RUN PICTURE file$, out()     the input from a JPEG or PNG file, the same way (a large JPEG decoded at a half, a
                                     quarter or an eighth of its size first, as LOAD JPG can)
     NN READ file$, a() [, type [, offset]]
                                     a file of numbers into a numeric array: FLOAT (32-bit, the default), DOUBLE (64-bit)
                                     or BYTE (0 to 255), starting at byte 'offset' (0) of the file
     NN STAT                         the model's layers printed
     NN TIME t                       t given the last RUN's time in mS: the network alone
     NN CLOSE                        the module unloaded, and the model with it (the firmware's)

   The input is quantised as TinyMaix's model expects: each number divided by the first layer's scale, its zero point
   added, rounded and kept within -128 to 127. The outputs are given back as floats (TinyMaix's dequantised outputs,
   or the output layer's scale and zero point applied here when the model leaves them as integers).

   Scaling to the model's size: each output pixel the average of the pixels it covers, or the nearest pixel when the
   picture is smaller than the model's input. The pixels of SCREEN (gfx_read) and the decoders' memory (picture_decode)
   are MMBasic's temporary memory (B->temp), freed when the statement ends.

   Ctrl-C stops a RUN between two layers. The model and TinyMaix's buffers are malloc()'s, from the module's heap: as
   NN's, the size the model needs (NN OPEN reads it from the model's header); as USER's, build.py --heap, 1 MB
   (make.py), enough for MobileNet v1 0.25 at 128 x 128 (485 KB and 96 KB). The C files of
   TinyMaix (Apache License 2.0, Copyright 2022 Sipeed Technology Co., Ltd.) are built with it as they are. This file is
   the firmware's licence.

   The same file builds for the PicoMite (its apps/nn/make.py, the PicoMite's tools/sdk: a USER module on the
   PicoMitePC3), where the module's heap is in the PSRAM. Its loader has no gfx_read or picture_decode, so there RUN
   SCREEN and RUN PICTURE are refused and the input comes in an array (PMIMG_API_VERSION, which only the PicoMite's
   loader/pmimg.h defines, tells the two apart). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "cmm2user.h"
#include "tinymaix.h"

static const struct cmm2_basic *B;
static uint8_t *bin;                    /* the model file, in the module's heap */
static tm_mdl_t mdl;                    /* TinyMaix's state for it */
static tm_mat_t in;                     /* the input, at the start of TinyMaix's main buffer */
static int loaded;
static tml_head_t *outh;                /* the output layer */
static int nin, nout;                   /* the input's and the output's numbers */
static double lastms;                   /* the last RUN's time */

uint32_t nn_micros(void) { return (uint32_t)cmm2->micros(); }

static void freemodel(void) {
    if(mdl.main_alloc && mdl.buf) free(mdl.buf);
    if(mdl.subbuf) free(mdl.subbuf);
    if(bin) free(bin);
    memset(&mdl, 0, sizeof(mdl));
    bin = NULL;
    loaded = 0;
}

static char *skip(char *p) { while(*p == ' ') p++; return p; }
static void end_of(char *p) { if(*skip(p)) B->error("Unexpected text: $", skip(p)); }
#ifdef PMIMG_API_VERSION   /* the PicoMite has no NN command: USER MODEL opens a model there */
static void need_model(void) { if(!loaded) B->error("No model: USER MODEL first"); }
#else
static void need_model(void) { if(!loaded) B->error("No model: NN OPEN first"); }
#endif

/* after each layer: Ctrl-C leaves the RUN there, as a break leaves any command */
static tm_err_t layer_cb(tm_mdl_t *m, tml_head_t *lh) {
    (void)m; (void)lh;
    B->check_abort();
    return TM_OK;
}

static int count(const uint16_t *d) { return (int)d[1] * d[2] * d[3]; }

/* USER MODEL file$ */
static void c_model(char *p) {
    char name[CMM2_STRINGSIZE + 1];
    uint8_t *lb, *end;
    FILE *f;
    long n;
    int i, res;
    strcpy(name, B->get_cstring(p));
    freemodel();
    f = fopen(name, "rb");
    if(f == NULL) B->error("Cannot open $", name);
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if(n < (long)sizeof(tm_mdlbin_t)) { fclose(f); B->error("$ is not a TinyMaix model", name); }
    bin = malloc(n);
    if(bin == NULL) { fclose(f); B->error("The model needs % KB: more than the module has free", (int)(n / 1024 + 1)); }
    if(fread(bin, 1, n, f) != (size_t)n) { fclose(f); freemodel(); B->error("Cannot read $", name); }
    fclose(f);
    res = tm_load(&mdl, bin, NULL, layer_cb, &in);
    if(res != TM_OK) {
        int kb = (int)((((tm_mdlbin_t *)bin)->buf_size + ((tm_mdlbin_t *)bin)->sub_size) / 1024 + 1);
        freemodel();
        if(res == TM_ERR_MAGIC) B->error("$ is not a TinyMaix model", name);
        if(res == TM_ERR_MDLTYPE) B->error("$ is not an INT8 model", name);
        if(res == TM_ERR_OOM) B->error("Working memory needs % KB: more than the module has", kb);
        B->error("TinyMaix could not load the model (error %)", res);
    }
    /* the layers must lie inside the file; the output layer is the one marked so */
    outh = NULL;
    lb = mdl.b->layers_body;
    end = bin + n;
    for(i = 0; i < mdl.b->layer_cnt; i++) {
        tml_head_t *h = (tml_head_t *)lb;
        if(lb + sizeof(tml_head_t) > end || h->size == 0 || lb + h->size > end) { freemodel(); B->error("$ is damaged", name); }
        if(h->is_out) outh = h;
        lb += h->size;
    }
    if(outh == NULL || mdl.b->output_cnt != 1) { freemodel(); B->error("$ must have one output", name); }
    nin = count(mdl.b->in_dims);
    nout = count(outh->out_dims);
    loaded = 1;
}

static void setint(char *v, int n) {
    cmm2_value r;
    memset(&r, 0, sizeof(r));
    r.type = CMM2_T_INT;
    r.i = n;
    B->assign(v, &r);
}

/* USER INFO w, h, c, n */
static void c_info(char *p) {
    char *argv[7];
    int argc;
    need_model();
    B->getargs(&p, 7, ",", argv, &argc);
    if(argc != 7) B->error("Argument count");
    setint(argv[0], mdl.b->in_dims[2]);
    setint(argv[2], mdl.b->in_dims[1]);
    setint(argv[4], mdl.b->in_dims[3]);
    setint(argv[6], nout);
}

/* a whole array of floating point numbers: its data */
static double *floats(char *a, int argno, int mode, int *n) {
    cmm2_var v;
    double *d = B->var(a, mode, &v);
    if(!v.dims || v.type != CMM2_T_NBR) B->error("Argument % must be a floating point array", argno);
    *n = v.elements;
    return d;
}

/* ---- the input ---- */
static double in_s, in_zp;              /* the first layer's input scale and zero point */

/* element i of the input: v quantised as the model takes it, rounded and kept within -128 to 127 */
static void put(int i, double v) {
    double q = round(v / in_s + in_zp);
    in.data[i] = (mtype_t)(q < -128 ? -128 : q > 127 ? 127 : q);
}

#ifndef PMIMG_API_VERSION   /* the PicoMite's loader (loader/pmimg.h) has no gfx_read or picture_decode yet: SCREEN and
                               PICTURE are the Colour Maximite 2's, and the PicoMite's input comes in an array */
/* a picture of sw x sh pixels scaled to the model's input, a row at a time, top down: each input pixel the average
   of the pixels it covers, or the nearest one where the picture is the smaller; red, green and blue (3 channels) or
   the brightness (1), 0 to 255, made 0 to 1 */
typedef struct {
    int sw, sh, W, H, C;
    int cur, rows;                      /* the input row being added up, and the picture's rows in it so far */
    float *acc, *row;                   /* W * C each */
} rs_t;

static void rs_init(rs_t *z, int sw, int sh) {
    z->sw = sw;
    z->sh = sh;
    z->W = mdl.b->in_dims[2];
    z->H = mdl.b->in_dims[1];
    z->C = mdl.b->in_dims[3];
    if(z->C != 1 && z->C != 3) B->error("SCREEN and PICTURE need a model whose input has 1 or 3 channels");
    z->cur = z->rows = 0;
    z->acc = B->temp(z->W * z->C * sizeof(float));
    z->row = B->temp(z->W * z->C * sizeof(float));
}

static void rs_flush(rs_t *z) {
    int i, n = z->W * z->C;
    if(z->rows) for(i = 0; i < n; i++) put(z->cur * n + i, z->acc[i] / z->rows / 255.0);
    memset(z->acc, 0, n * sizeof(float));
    z->rows = 0;
}

/* row y of the picture: its pixels step bytes apart, red, green and blue at r, g and b in each */
static void rs_row(rs_t *z, int y, const uint8_t *px, int step, int r, int g, int b) {
    int ox, oy, x, x0, x1, c, n = z->W * z->C;
    for(ox = 0; ox < z->W; ox++) {
        float s[3] = {0, 0, 0};
        if(z->sw >= z->W) { x0 = ox * z->sw / z->W; x1 = (ox + 1) * z->sw / z->W; }
        else { x0 = (2 * ox + 1) * z->sw / (2 * z->W); x1 = x0 + 1; }
        for(x = x0; x < x1; x++) { const uint8_t *q = px + x * step; s[0] += q[r]; s[1] += q[g]; s[2] += q[b]; }
        for(c = 0; c < 3; c++) s[c] /= (float)(x1 - x0);
        if(z->C == 3) { z->row[ox * 3] = s[0]; z->row[ox * 3 + 1] = s[1]; z->row[ox * 3 + 2] = s[2]; }
        else z->row[ox] = 0.299f * s[0] + 0.587f * s[1] + 0.114f * s[2];
    }
    if(z->sh >= z->H) {
        oy = (int)((int64_t)y * z->H / z->sh);
        if(oy != z->cur) { rs_flush(z); z->cur = oy; }
        for(c = 0; c < n; c++) z->acc[c] += z->row[c];
        z->rows++;
    } else
        for(oy = 0; oy < z->H; oy++)
            if((2 * oy + 1) * z->sh / (2 * z->H) == y)
                for(c = 0; c < n; c++) put(oy * n + c, z->row[c] / 255.0);
}

static void rs_end(rs_t *z) { if(z->sh >= z->H) rs_flush(z); }

/* RUN SCREEN's input: the area's pixels (blue, green, red) */
static void screen(int x, int y, int w, int h) {
    rs_t z;
    uint8_t *buf;
    int i;
    rs_init(&z, w, h);
    buf = B->temp(w * h * 3);
    if(cmm2->gfx_read(x, y, w, h, buf) != 0) B->error("$", cmm2->io_error());
    for(i = 0; i < h; i++) rs_row(&z, i, buf + i * w * 3, 3, 2, 1, 0);
    rs_end(&z);
}

/* RUN PICTURE's input: a JPEG or PNG decoded by the firmware, its rows (red, green, blue, alpha) scaled as they come */
static void *p_alloc(uint32_t size, void *user) { (void)user; return B->temp(size); }
static void p_release(void *p, void *user) { (void)p; (void)user; }
static int p_row(void *user, uint32_t y, const uint8_t *rgba, uint32_t width) {
    (void)width;
    rs_row((rs_t *)user, (int)y, rgba, 4, 0, 1, 2);
    return 1;
}
static void p_error(int res, const char *f) {
    if(res == CMM2_PICTURE_EKIND) B->error("$ is neither a JPEG nor a PNG", f);
    if(res == CMM2_PICTURE_EMEM) B->error("Not enough memory to decode $", f);
    B->error("$: $", f, cmm2->io_error());
}
static void picture(char *file) {
    char f[CMM2_STRINGSIZE + 1];
    cmm2_picture pic;
    cmm2_picture_info info;
    rs_t z;
    int s = 1, res, W = mdl.b->in_dims[2], H = mdl.b->in_dims[1];
    strcpy(f, file);
    memset(&pic, 0, sizeof(pic));
    pic.file = f;
    pic.alloc = p_alloc;
    pic.release = p_release;
    pic.row = p_row;
    pic.user = &z;
    pic.scale = 1;
    if((res = cmm2->picture_info(&pic, &info)) < 0) p_error(res, f);
    if(info.kind == CMM2_PICTURE_JPEG)          /* a JPEG decoded smaller while it stays as large as the input */
        while(s < 8 && (int)((info.width + 2 * s - 1) / (2 * s)) >= W && (int)((info.height + 2 * s - 1) / (2 * s)) >= H) s *= 2;
    pic.scale = s;
    rs_init(&z, (info.width + s - 1) / s, (info.height + s - 1) / s);
    if((res = cmm2->picture_decode(&pic)) < 0) p_error(res, f);
    rs_end(&z);
}

/* USER RUN in(), out() */
#endif

static void c_run(char *p) {
    char *argv[9], *q;
    int argc, n, i, k, res;
    double *x, *y;
    uint64_t t0;
    tm_mat_t outs[1];
    tml_head_t *l0;
    need_model();
    l0 = (tml_head_t *)mdl.b->layers_body;
    in_s = l0->in_s;
    in_zp = l0->in_zp;
#ifndef PMIMG_API_VERSION
    if((q = B->checkstring(p, "SCREEN")) != NULL) {
        B->getargs(&q, 9, ",", argv, &argc);
        if(argc != 9) B->error("Argument count");
        screen((int)B->get_integer(argv[0]), (int)B->get_integer(argv[2]), (int)B->get_int(argv[4], 1, 4096),
               (int)B->get_int(argv[6], 1, 4096));
        k = 8;
    } else if((q = B->checkstring(p, "PICTURE")) != NULL) {
        B->getargs(&q, 3, ",", argv, &argc);
        if(argc != 3) B->error("Argument count");
        picture(B->get_cstring(argv[0]));
        k = 2;
    } else {
#else
    (void)q;
    if(B->checkstring(p, "SCREEN") != NULL || B->checkstring(p, "PICTURE") != NULL)
        B->error("RUN SCREEN and PICTURE are not on the PicoMite: use an array");
    {
#endif
        B->getargs(&p, 3, ",", argv, &argc);
        if(argc != 3) B->error("Argument count");
        x = floats(argv[0], 1, CMM2_VAR_READ, &n);
        if(n != nin) B->error("The model's input is % numbers; the array has %", nin, n);
        for(i = 0; i < nin; i++) put(i, x[i]);
        k = 2;
    }
    y = floats(argv[k], 2, CMM2_VAR_WRITE, &n);
    if(n != nout) B->error("The model has % outputs; the array has %", nout, n);
    t0 = cmm2->micros();
    res = tm_run(&mdl, &in, outs);
    lastms = (double)(cmm2->micros() - t0) / 1000.0;
    if(res != TM_OK) B->error("The model failed: TinyMaix's error %", res);
    if(mdl.b->out_deq)
        for(i = 0; i < nout; i++) y[i] = outs[0].dataf[i];
    else
        for(i = 0; i < nout; i++) y[i] = (double)outh->out_s * ((double)outs[0].data[i] - (double)outh->out_zp);
}

/* USER READ file$, a() [, FLOAT | DOUBLE | BYTE [, offset]] */
static void c_read(char *p) {
    char *argv[7], name[CMM2_STRINGSIZE + 1], *a;
    int argc, size = 4, i, k, done, chunk;
    long offset = 0;
    uint8_t *buf;
    cmm2_var v;
    FILE *f;
    B->getargs(&p, 7, ",", argv, &argc);
    if(argc != 3 && argc != 5 && argc != 7) B->error("Argument count");
    strcpy(name, B->get_cstring(argv[0]));
    a = B->var(argv[2], CMM2_VAR_WRITE, &v);
    if(!v.dims || !(v.type & (CMM2_T_NBR | CMM2_T_INT))) B->error("Argument 2 must be a numeric array");
    if(argc >= 5) {
        if(B->checkstring(argv[4], "FLOAT")) size = 4;
        else if(B->checkstring(argv[4], "DOUBLE")) size = 8;
        else if(B->checkstring(argv[4], "BYTE")) size = 1;
        else B->error("The type is FLOAT, DOUBLE or BYTE");
    }
    if(argc == 7) offset = (long)B->get_integer(argv[6]);
    if(offset < 0) B->error("The offset cannot be negative");
    buf = B->temp(4096);
    f = fopen(name, "rb");
    if(f == NULL) B->error("Cannot open $", name);
    if(fseek(f, offset, SEEK_SET)) { fclose(f); B->error("Cannot read $", name); }
    for(done = 0; done < v.elements; done += chunk) {
        chunk = v.elements - done < 4096 / size ? v.elements - done : 4096 / size;
        if(fread(buf, size, chunk, f) != (size_t)chunk) { fclose(f); B->error("$ is too short", name); }
        for(i = 0; i < chunk; i++) {
            double d;
            float fl;
            k = done + i;
            if(size == 4) { memcpy(&fl, buf + i * 4, 4); d = fl; }
            else if(size == 8) memcpy(&d, buf + i * 8, 8);
            else d = buf[i];
            if(v.type == CMM2_T_NBR) ((double *)a)[k] = d;
            else ((int64_t *)a)[k] = (int64_t)llround(d);
        }
        B->check_abort();
    }
    fclose(f);
}

/* USER STAT */
static void c_stat(char *p) {
    end_of(p);
    need_model();
    tm_stat(mdl.b);
}

/* NN TIME t */
static void c_time(char *p) {
    cmm2_value r;
    memset(&r, 0, sizeof(r));
    r.type = CMM2_T_NBR;
    r.f = lastms;
    B->assign(p, &r);
}

/* NN FREE (USER FREE) */
static void c_free(char *p) {
    end_of(p);
    freemodel();
}

/* USER(TIME) */
static void f_time(char *p, cmm2_value *r) {
    end_of(p);
    r->type = CMM2_T_NBR;
    r->f = lastms;
}

typedef struct { const char *name; void (*fn)(char *p); } command_t;
typedef struct { const char *name; void (*fn)(char *p, cmm2_value *r); } function_t;
static const command_t commands[] = {
    {"OPEN", c_model}, {"MODEL", c_model}, {"INFO", c_info}, {"RUN", c_run}, {"READ", c_read}, {"STAT", c_stat},
    {"TIME", c_time}, {"FREE", c_free},
};
static const function_t functions[] = {
    {"TIME", f_time},
};

static void command(char *line) {
    char *p;
    for(unsigned i = 0; i < sizeof(commands) / sizeof(commands[0]); i++)
        if((p = B->checkstring(line, commands[i].name)) != NULL) { commands[i].fn(p); return; }
    B->error("Unknown command: OPEN, INFO, RUN, READ, STAT or TIME");
}

static void function(char *args, cmm2_value *r) {
    char *p;
    for(unsigned i = 0; i < sizeof(functions) / sizeof(functions[0]); i++)
        if((p = B->checkstring(args, functions[i].name)) != NULL) { functions[i].fn(p, r); return; }
    B->error("Unknown USER function: TIME");
}

/* before the module goes: the model's memory is the module's heap, which goes with it, but let it go tidily */
static void forget(void) { freemodel(); }

static const cmm2user_head table = {
    {CMM2MOD_MAGIC, CMM2USER_VERSION, forget},
    CMM2USER_MAGIC,
    command,
    function,
};

const void *module_main(void) {
    B = cmm2_start->basic;
    if(B == NULL || B->version < CMM2USER_VERSION || B->size < sizeof(struct cmm2_basic))
        return NULL;
    return &table;
}
