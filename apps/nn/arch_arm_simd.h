/* Copyright 2022 Sipeed Technology Co., Ltd. All Rights Reserved.
Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at
    http://www.apache.org/licenses/LICENSE-2.0
Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
==============================================================================*/

#include "stdlib.h"
#include "stdint.h"
#include "math.h"
#include "tm_port.h"

//ARM SIMD instruction acceleration
//https://www.keil.com/pack/doc/CMSIS/Core/html/group__intrinsic__SIMD__gr.html

//sum = SUM(Ai*Bi)
// apps/nn (12 Dec 2026): tm_dot_prod and tm_dot_prod_pack2 written with the ACLE intrinsics of the same instructions
// (SXTB16 and SMLAD, and ROR as a C rotate) in place of TinyMaix's inline assembly, which names nine registers and which GCC 13 could not fit
// beside the registers the Colour Maximite 2's SDK build keeps ("'asm' operand has impossible constraints"). The sums
// are of integers, so they are the same as the assembly's and arch_cpu.h's. A loop of fewer than four elements no
// longer goes once round the four-at-a-time loop (the assembly's subs/bgt did, with cnt 0).
#include <string.h>
#include <arm_acle.h>
#define TM_ROR8(x) (((x) >> 8) | ((x) << 24))   // ROR #8: GCC 13's arm_acle.h has no rotate

TM_INLINE void tm_dot_prod(mtype_t* sptr, mtype_t* kptr,uint32_t size, sumtype_t* result)
{
    uint32_t cnt = size/4, a, b;
    int32_t sum = 0;
    while(cnt--) {
        memcpy(&a, sptr, 4); sptr += 4;          // (word loads: the M7 takes them unaligned)
        memcpy(&b, kptr, 4); kptr += 4;
        sum = __smlad(__sxtb16(a), __sxtb16(b), sum);
        sum = __smlad(__sxtb16(TM_ROR8(a)), __sxtb16(TM_ROR8(b)), sum);
    }
    cnt = size % 4;
    while (cnt){
        sum += (int32_t) ((int16_t) *sptr++ * *kptr++);
        cnt--;
    }
    *result = sum;
    return;
}

TM_INLINE  void tm_dot_prod_pack2(mtype_t* sptr, mtype_t* kptr, uint32_t size, sumtype_t* result)
{
    uint32_t cnt = size/4, a, b0, b1;
    int32_t sum0 = 0;
    int32_t sum1 = 0;
    mtype_t* kptr0 = kptr;
    mtype_t* kptr1 = kptr+size;
    while(cnt--) {
        memcpy(&a, sptr, 4); sptr += 4;
        memcpy(&b0, kptr0, 4); kptr0 += 4;
        memcpy(&b1, kptr1, 4); kptr1 += 4;
        int32_t a02 = __sxtb16(a), a13 = __sxtb16(TM_ROR8(a));
        sum0 = __smlad(a02, __sxtb16(b0), sum0);
        sum0 = __smlad(a13, __sxtb16(TM_ROR8(b0)), sum0);
        sum1 = __smlad(a02, __sxtb16(b1), sum1);
        sum1 = __smlad(a13, __sxtb16(TM_ROR8(b1)), sum1);
    }
    cnt = size % 4;
    while (cnt){
        sum0 += (int32_t) ((int16_t) *sptr * *kptr0++);
        sum1 += (int32_t) ((int16_t) *sptr++ * *kptr1++);
        cnt--;
    }
    result[0] = sum0;
    result[1] = sum1;
    return;
}

TM_INLINE void tm_dot_prod_gap_3x3x1(mtype_t* sptr, mtype_t* kptr, uint32_t* k_oft, sumtype_t* result)
{
    *result = sptr[k_oft[0]]*kptr[0] + sptr[k_oft[1]]*kptr[1] + sptr[k_oft[2]]*kptr[2] + \
        sptr[k_oft[3]]*kptr[3] + sptr[k_oft[4]]*kptr[4] + sptr[k_oft[5]]*kptr[5] + \
        sptr[k_oft[6]]*kptr[6] + sptr[k_oft[7]]*kptr[7] + sptr[k_oft[8]]*kptr[8] ;
    return;                  
}

TM_INLINE void tm_dot_prod_3x3x1(mtype_t* sptr, mtype_t* kptr, sumtype_t* result)
{
    *result = sptr[0]*kptr[0] + sptr[1]*kptr[1] + sptr[2]*kptr[2] + \
        sptr[3]*kptr[3] + sptr[4]*kptr[4] + sptr[5]*kptr[5] + \
        sptr[6]*kptr[6] + sptr[7]*kptr[7] + sptr[8]*kptr[8] ;
    return;
}

#if (TM_MDL_TYPE==TM_MDL_FP32) || (TM_MDL_TYPE==TM_MDL_FP16) 

TM_INLINE void tm_postprocess_sum(int n, sumtype_t* sums, btype_t* bs, int act, mtype_t* outp, \
    sctype_t* scales, sctype_t out_s, zptype_t out_zp)
{
    for(int i = 0; i < n; i++) {
        sumtype_t sum = sums[i];
        sum += bs[i];
        switch(act){    //activation func
        case TM_ACT_RELU:
        case TM_ACT_RELU6: //treat relu6 as relu in float mode //speed up
            sum = sum>0?sum:0;
            break;
        //    sum = sum>0?sum:0;
        //    sum = sum>6?6:sum;
        //    break;
        default:
            break;
        }
        outp[i] = (mtype_t)sum;
    }
    return;
}

#elif (TM_MDL_TYPE==TM_MDL_INT8) || (TM_MDL_TYPE==TM_MDL_INT16) 

#if !TM_FASTSCALE
TM_INLINE void tm_postprocess_sum(int n, sumtype_t* sums, btype_t* bs, int act, mtype_t* outp, sctype_t* scales, sctype_t out_s_inv, zptype_t out_zp)
#else
TM_INLINE void tm_postprocess_sum(int n, sumtype_t* sums, btype_t* bs, int act, mtype_t* outp, int32_t* scales, int32_t out_s, zptype_t out_zp)
#endif
{
    for(int i = 0; i < n; i++) {
        sumtype_t sum = sums[i];
        sum += bs[i];
        #if !TM_FASTSCALE
            float sumf = sum*scales[i];
        #else 
            sumtype_t sumf = (sum<<TM_FASTSCALE_SHIFT)/scales[i];
        #endif
        switch(act){    //activation func
        case TM_ACT_RELU:
            sumf = sumf>0?sumf:0;
            break;
        case TM_ACT_RELU6:
            sumf = sumf>0?sumf:0;
        #if (!TM_FASTSCALE)
            sumf = sumf>6?6:sumf;
        #else
            sumf = sumf>(6<<TM_FASTSCALE_SHIFT)?(6<<TM_FASTSCALE_SHIFT):sumf;
        #endif
            break;
        default:
            break;
        }
        #if !TM_FASTSCALE
            outp[i] = (mtype_t)(sumf*out_s_inv + out_zp);  //(mtype_t)((int)(sumf/out_s) + out_zp) //(mtype_t)((int)(sumf/out_s +0.5) + out_zp)
        #else 
            outp[i] = (mtype_t)(((sumf*out_s)>>(TM_FASTSCALE_SHIFT+TM_FASTSCALE_SHIFT))+out_zp);
        #endif
    }
    return;
}
#endif
