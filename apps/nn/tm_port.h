/* tm_port.h: TinyMaix's settings for nn.mod on the Colour Maximite 2 and the PicoMite (make.py copies TinyMaix's sources to
   out/tm/ and puts this file there in place of TinyMaix's own include/tm_port.h, which tinymaix.h would otherwise find
   beside itself). The same settings as TinyMaix's own but for these: the M7's DSP instructions (TM_ARCH_ARM_SIMD), and
   TM_ARCH and TM_OPT_LEVEL can be given on the compiler's command line (-DTM_ARCH=0 for plain C: the PC reference,
   apps/nn/ref/nnref.c, is built that way). Its printing goes through printf, which in a --user module is the
   firmware's own. Based on TinyMaix's tm_port.h: Copyright 2022 Sipeed Technology Co., Ltd., Apache License 2.0. */
#ifndef __TM_PORT_H
#define __TM_PORT_H

#define TM_ARCH_CPU         (0) //default, pure cpu compute
#define TM_ARCH_ARM_SIMD    (1) //ARM Cortex M4/M7, etc.
#define TM_ARCH_ARM_NEON    (2) //ARM Cortex A7, etc.
#define TM_ARCH_ARM_MVEI    (3) //ARMv8.1: M55, etc.
#define TM_ARCH_RV32P       (4) //T-head E907, etc.
#define TM_ARCH_RV64V       (5) //T-head C906,C910, etc.
#define TM_ARCH_CSKYV2      (6) //cskyv2 with dsp core
#define TM_ARCH_X86_SSE2    (7) //x86 sse2

#define TM_OPT0             (0) //default, least code and buf
#define TM_OPT1             (1) //opt for speed, need more code and buf
#define TM_OPT2             (2) //TODO

#ifndef TM_ARCH
#define TM_ARCH         TM_ARCH_ARM_SIMD
#endif
#ifndef TM_OPT_LEVEL
#define TM_OPT_LEVEL    TM_OPT0
#endif
#define TM_MDL_TYPE     TM_MDL_INT8
#define TM_FASTSCALE    (0)         //the M7 has an FPU
#define TM_LOCAL_MATH   (0)
#define TM_ENABLE_STAT  (1)         //USER STAT prints the model's layers

#define TM_MAX_CSIZE    (1000)      //max channel num //used if INT8 mdl  //cost TM_MAX_CSIZE*4 Byte
#define TM_MAX_KSIZE    (5*5)       //max kernel_size   //cost TM_MAX_KSIZE*4 Byte
#define TM_MAX_KCSIZE   (3*3*256)   //max kernel_size*channels //cost TM_MAX_KSIZE*sizeof(mtype_t) Byte

#define TM_INLINE       __attribute__((always_inline)) static inline
#define TM_WEAK         __attribute__((weak))

#define tm_malloc(x)    malloc(x)
#define tm_free(x)      free(x)

#define TM_PRINTF(...) printf(__VA_ARGS__)
#define TM_DBG(...)                 //TinyMaix's debugging lines left out (USER STAT's table stays)
#define TM_DBGL()

uint32_t nn_micros(void);           //nnmod.c (cmm2->micros()), nnref.c (the PC's clock)
#define TM_GET_US()        nn_micros()
#define TM_DBGT_INIT()     uint32_t _start,_finish;float _time;_start=TM_GET_US();
#define TM_DBGT_START()    _start=TM_GET_US();
#define TM_DBGT(x)         {_finish=TM_GET_US();\
                            _time = (float)(_finish-_start)/1000.0;\
                            TM_PRINTF("===%s use %.3f ms\n", (x), _time);\
                            _start=TM_GET_US();}

#define TM_EN_PERF 0
#define  TM_GET_TICK(x)
#define  TM_TICK_PERUS
#define  TM_PERF_REG(x)
#define  TM_PERF_EXTREG(x)
#define  TM_PERF_INIT(x)
#define  TM_PERF_START(x)
#define  TM_PERF_ADD(x)
#define  TM_PERF_PRINT(x)

#endif
