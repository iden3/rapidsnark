#include "bls12381fq.hpp"
#include <cstdint>
#include <cstring>
#include <cassert>

Bls12381FqElement Bls12381Fq_q  = {0, 0x80000000, {0xb9feffffffffaaab,0x1eabfffeb153ffff,0x6730d2a0f6b0f624,0x64774b84f38512bf,0x4b1ba7b6434bacd7,0x1a0111ea397fe69a}};
Bls12381FqElement Bls12381Fq_R2 = {0, 0x80000000, {0xf4df1f341c341746,0x0a76e6a609d104f1,0x8de5476c4c95b6d5,0x67eb88a9939d83c0,0x9a793e85b519952d,0x11988fe592cae3aa}};
Bls12381FqElement Bls12381Fq_R3 = {0, 0x80000000, {0xed48ac6bd94ca1e0,0x315f831e03a7adf8,0x9a53352a615e29dd,0x34c04e5e921e1761,0x2512d43565724728,0x0aa6346091755d4d}};

static Bls12381FqRawElement half = {0xdcff7fffffffd555,0x0f55ffff58a9ffff,0xb39869507b587b12,0xb23ba5c279c2895f,0x258dd3db21a5d66b,0x0d0088f51cbff34d};
static Bls12381FqRawElement zero = {0};


void Bls12381Fq_copy(PBls12381FqElement r, const PBls12381FqElement a)
{
    *r = *a;
}

void Bls12381Fq_toNormal(PBls12381FqElement r, PBls12381FqElement a)
{
    if (a->type == Bls12381Fq_LONGMONTGOMERY)
    {
        r->type = Bls12381Fq_LONG;
        Bls12381Fq_rawFromMontgomery(r->longVal, a->longVal);
    }
    else
    {
        Bls12381Fq_copy(r, a);
    }
}

static inline int has_mul32_overflow(int64_t val)
{
    int64_t sign = val >> 31;

    if (sign)
    {
        sign = ~sign;
    }

    return sign ? 1 : 0;
}

static inline int Bls12381Fq_rawSMul(int64_t *r, int32_t a, int32_t b)
{
    *r = (int64_t)a * b;

    return has_mul32_overflow(*r);
}

static inline void mul_s1s2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    int64_t result;

    int overflow = Bls12381Fq_rawSMul(&result, a->shortVal, b->shortVal);

    if (overflow)
    {
        Bls12381Fq_rawCopyS2L(r->longVal, result);
        r->type = Bls12381Fq_LONG;
        r->shortVal = 0;
    }
    else
    {
        // done the same way as in intel asm implementation
        r->shortVal = (int32_t)result;
        r->type = Bls12381Fq_SHORT;
        //

        Bls12381Fq_rawCopyS2L(r->longVal, result);
        r->type = Bls12381Fq_LONG;
        r->shortVal = 0;
    }
}

static inline void mul_l1nl2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381Fq_rawMMul(r->longVal, a->longVal, b->longVal);
    Bls12381Fq_rawMMul(r->longVal, r->longVal, Bls12381Fq_R3.longVal);
}

static inline void mul_l1nl2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;
    Bls12381Fq_rawMMul(r->longVal, a->longVal, b->longVal);
}

static inline void mul_l1ml2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;
    Bls12381Fq_rawMMul(r->longVal, a->longVal, b->longVal);
}

static inline void mul_l1ml2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;
    Bls12381Fq_rawMMul(r->longVal, a->longVal, b->longVal);
}

static inline void mul_l1ns2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    if (b->shortVal < 0)
    {
        int64_t b_shortVal = b->shortVal;
        Bls12381Fq_rawMMul1(r->longVal, a->longVal, -b_shortVal);
        Bls12381Fq_rawNeg(r->longVal, r->longVal);
    }
    else
    {
        Bls12381Fq_rawMMul1(r->longVal, a->longVal, b->shortVal);
    }

    Bls12381Fq_rawMMul(r->longVal, r->longVal, Bls12381Fq_R3.longVal);
}

static inline void mul_s1nl2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    if (a->shortVal < 0)
    {
        int64_t a_shortVal = a->shortVal;
        Bls12381Fq_rawMMul1(r->longVal, b->longVal, -a_shortVal);
        Bls12381Fq_rawNeg(r->longVal, r->longVal);
    }
    else
    {
        Bls12381Fq_rawMMul1(r->longVal, b->longVal, a->shortVal);
    }

    Bls12381Fq_rawMMul(r->longVal, r->longVal, Bls12381Fq_R3.longVal);
}

static inline void mul_l1ms2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    if (b->shortVal < 0)
    {
        int64_t b_shortVal = b->shortVal;
        Bls12381Fq_rawMMul1(r->longVal, a->longVal, -b_shortVal);
        Bls12381Fq_rawNeg(r->longVal, r->longVal);
    }
    else
    {
        Bls12381Fq_rawMMul1(r->longVal, a->longVal, b->shortVal);
    }
}

static inline void mul_s1nl2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    if (a->shortVal < 0)
    {
        int64_t a_shortVal = a->shortVal;
        Bls12381Fq_rawMMul1(r->longVal, b->longVal, -a_shortVal);
        Bls12381Fq_rawNeg(r->longVal, r->longVal);
    }
    else
    {
        Bls12381Fq_rawMMul1(r->longVal, b->longVal, a->shortVal);
    }
}

static inline void mul_l1ns2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;
    Bls12381Fq_rawMMul(r->longVal, a->longVal, b->longVal);
}

static inline void mul_l1ms2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;
    Bls12381Fq_rawMMul(r->longVal, a->longVal, b->longVal);
}

static inline void mul_s1ml2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;
    Bls12381Fq_rawMMul(r->longVal, a->longVal, b->longVal);
}

static inline void mul_s1ml2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;
    Bls12381Fq_rawMMul(r->longVal, a->longVal, b->longVal);
}

void Bls12381Fq_mul(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    if (a->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_LONG)
        {
            if (a->type & Bls12381Fq_MONTGOMERY)
            {
                if (b->type & Bls12381Fq_MONTGOMERY)
                {
                    mul_l1ml2m(r, a, b);
                }
                else
                {
                    mul_l1ml2n(r, a, b);
                }
            }
            else
            {
                if (b->type & Bls12381Fq_MONTGOMERY)
                {
                    mul_l1nl2m(r, a, b);
                }
                else
                {
                    mul_l1nl2n(r, a, b);
                }
            }
        }
        else if (a->type & Bls12381Fq_MONTGOMERY)
        {
            if (b->type & Bls12381Fq_MONTGOMERY)
            {
                mul_l1ms2m(r, a, b);
            }
            else
            {
                mul_l1ms2n(r, a, b);
            }
        }
        else
        {
            if (b->type & Bls12381Fq_MONTGOMERY)
            {
                mul_l1ns2m(r, a, b);
            }
            else
            {
                mul_l1ns2n(r, a, b);
            }
        }
    }
    else if (b->type & Bls12381Fq_LONG)
    {
        if (a->type & Bls12381Fq_MONTGOMERY)
        {
            if (b->type & Bls12381Fq_MONTGOMERY)
            {
                mul_s1ml2m(r, a, b);
            }
            else
            {
                mul_s1ml2n(r,a, b);
            }
        }
        else if (b->type & Bls12381Fq_MONTGOMERY)
        {
            mul_s1nl2m(r, a, b);
        }
        else
        {
            mul_s1nl2n(r, a, b);
        }
    }
    else
    {
         mul_s1s2(r, a, b);
    }
}

void Bls12381Fq_toLongNormal(PBls12381FqElement r, PBls12381FqElement a)
{
    if (a->type & Bls12381Fq_LONG)
    {
        if (a->type & Bls12381Fq_MONTGOMERY)
        {
            Bls12381Fq_rawFromMontgomery(r->longVal, a->longVal);
            r->type = Bls12381Fq_LONG;
        }
        else
        {
            Bls12381Fq_copy(r, a);
        }
    }
    else
    {
        Bls12381Fq_rawCopyS2L(r->longVal, a->shortVal);
        r->type = Bls12381Fq_LONG;
        r->shortVal = 0;
    }
}

void Bls12381Fq_toMontgomery(PBls12381FqElement r, PBls12381FqElement a)
{
    if (a->type & Bls12381Fq_MONTGOMERY)
    {
        Bls12381Fq_copy(r, a);
    }
    else if (a->type & Bls12381Fq_LONG)
    {
        r->shortVal = a->shortVal;

        Bls12381Fq_rawMMul(r->longVal, a->longVal, Bls12381Fq_R2.longVal);

        r->type = Bls12381Fq_LONGMONTGOMERY;
    }
    else if (a->shortVal < 0)
    {
        int64_t a_shortVal = a->shortVal;
       Bls12381Fq_rawMMul1(r->longVal, Bls12381Fq_R2.longVal, -a_shortVal);
       Bls12381Fq_rawNeg(r->longVal, r->longVal);

       r->type = Bls12381Fq_SHORTMONTGOMERY;
    }
    else
    {
        Bls12381Fq_rawMMul1(r->longVal, Bls12381Fq_R2.longVal, a->shortVal);

        r->type = Bls12381Fq_SHORTMONTGOMERY;
    }
}

void Bls12381Fq_copyn(PBls12381FqElement r, PBls12381FqElement a, int n)
{
    std::memcpy(r, a, n * sizeof(Bls12381FqElement));
}

static inline int has_add32_overflow(int64_t val)
{
    int64_t signs = (val >> 31) & 0x3;

    return signs == 1 || signs == 2;
}

static inline int Bls12381Fq_rawSSub(int64_t *r, int32_t a, int32_t b)
{
    *r = (int64_t)a - b;

    return has_add32_overflow(*r);
}

static inline void sub_s1s2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    int64_t diff;

    int overflow = Bls12381Fq_rawSSub(&diff, a->shortVal, b->shortVal);

    if (overflow)
    {
        Bls12381Fq_rawCopyS2L(r->longVal, diff);
        r->type = Bls12381Fq_LONG;
        r->shortVal = 0;
    }
    else
    {
        r->type = Bls12381Fq_SHORT;
        r->shortVal = (int32_t)diff;
    }
}

static inline void sub_l1nl2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381Fq_rawSub(r->longVal, a->longVal, b->longVal);
}

static inline void sub_l1nl2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381FqElement a_m;
    Bls12381Fq_toMontgomery(&a_m, a);

    Bls12381Fq_rawSub(r->longVal, a_m.longVal, b->longVal);
}

static inline void sub_l1ml2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381Fq_rawSub(r->longVal, a->longVal, b->longVal);
}

static inline void sub_l1ml2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381FqElement b_m;
    Bls12381Fq_toMontgomery(&b_m, b);

    Bls12381Fq_rawSub(r->longVal, a->longVal, b_m.longVal);
}

static inline void sub_s1l2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    if (a->shortVal >= 0)
    {
        Bls12381Fq_rawSubSL(r->longVal, a->shortVal, b->longVal);
    }
    else
    {
        int64_t a_shortVal = a->shortVal;
        Bls12381Fq_rawNegLS(r->longVal, b->longVal, -a_shortVal);
    }
}

static inline void sub_l1ms2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381FqElement b_m;
    Bls12381Fq_toMontgomery(&b_m, b);

    Bls12381Fq_rawSub(r->longVal, a->longVal, b_m.longVal);
}

static inline void sub_s1nl2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381FqElement a_m;
    Bls12381Fq_toMontgomery(&a_m, a);

    Bls12381Fq_rawSub(r->longVal, a_m.longVal, b->longVal);
}

static inline void sub_l1ns2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    if (b->shortVal < 0)
    {
        int64_t b_shortVal = b->shortVal;
        Bls12381Fq_rawAddLS(r->longVal, a->longVal, -b_shortVal);
    }
    else
    {
        Bls12381Fq_rawSubLS(r->longVal, a->longVal, b->shortVal);
    }
}

static inline void sub_l1ms2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381Fq_rawSub(r->longVal, a->longVal, b->longVal);
}

static inline void sub_s1ml2m(PBls12381FqElement r,PBls12381FqElement a,PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381Fq_rawSub(r->longVal, a->longVal, b->longVal);
}

void Bls12381Fq_sub(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    if (a->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_LONG)
        {
            if (a->type & Bls12381Fq_MONTGOMERY)
            {
                if (b->type & Bls12381Fq_MONTGOMERY)
                {
                    sub_l1ml2m(r, a, b);
                }
                else
                {
                    sub_l1ml2n(r, a, b);
                }
            }
            else if (b->type & Bls12381Fq_MONTGOMERY)
            {
                sub_l1nl2m(r, a, b);
            }
            else
            {
                sub_l1nl2n(r, a, b);
            }
        }
        else if (a->type & Bls12381Fq_MONTGOMERY)
        {
            if (b->type & Bls12381Fq_MONTGOMERY)
            {
                sub_l1ms2m(r, a, b);
            }
            else
            {
                sub_l1ms2n(r, a, b);
            }
        }
        else
        {
            sub_l1ns2(r, a, b);
        }
    }
    else if (b->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_MONTGOMERY)
        {
            if (a->type & Bls12381Fq_MONTGOMERY)
            {
               sub_s1ml2m(r,a,b);
            }
            else
            {
               sub_s1nl2m(r,a,b);
            }
        }
        else
        {
            sub_s1l2n(r,a,b);
        }
    }
    else
    {
         sub_s1s2(r, a, b);
    }
}

static inline int Bls12381Fq_rawSAdd(int64_t *r, int32_t a, int32_t b)
{
    *r = (int64_t)a + b;

    return has_add32_overflow(*r);
}

static inline void add_s1s2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    int64_t sum;

    int overflow = Bls12381Fq_rawSAdd(&sum, a->shortVal, b->shortVal);

    if (overflow)
    {
        Bls12381Fq_rawCopyS2L(r->longVal, sum);
        r->type = Bls12381Fq_LONG;
        r->shortVal = 0;
    }
    else
    {
        r->type = Bls12381Fq_SHORT;
        r->shortVal = (int32_t)sum;
    }
}

static inline void add_l1nl2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381Fq_rawAdd(r->longVal, a->longVal, b->longVal);
}

static inline void add_l1nl2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381FqElement a_m;
    Bls12381Fq_toMontgomery(&a_m, a);

    Bls12381Fq_rawAdd(r->longVal, a_m.longVal, b->longVal);
}

static inline void add_l1ml2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;
    Bls12381Fq_rawAdd(r->longVal, a->longVal, b->longVal);
}

static inline void add_l1ml2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381FqElement b_m;
    Bls12381Fq_toMontgomery(&b_m, b);

    Bls12381Fq_rawAdd(r->longVal, a->longVal, b_m.longVal);
}

static inline void add_s1l2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    if (a->shortVal >= 0)
    {
        Bls12381Fq_rawAddLS(r->longVal, b->longVal, a->shortVal);
    }
    else
    {
        int64_t a_shortVal = a->shortVal;
        Bls12381Fq_rawSubLS(r->longVal, b->longVal, -a_shortVal);
    }
}

static inline void add_l1ms2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement b_m;

    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381Fq_toMontgomery(&b_m, b);

    Bls12381Fq_rawAdd(r->longVal, a->longVal, b_m.longVal);
}

static inline void add_s1nl2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381FqElement m_a;
    Bls12381Fq_toMontgomery(&m_a, a);

    Bls12381Fq_rawAdd(r->longVal, m_a.longVal, b->longVal);
}

static inline void add_l1ns2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    if (b->shortVal >= 0)
    {
        Bls12381Fq_rawAddLS(r->longVal, a->longVal, b->shortVal);
    }
    else
    {
        int64_t b_shortVal = b->shortVal;
        Bls12381Fq_rawSubLS(r->longVal, a->longVal, -b_shortVal);
    }
}

static inline void add_l1ms2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381Fq_rawAdd(r->longVal, a->longVal, b->longVal);
}

static inline void add_s1ml2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONGMONTGOMERY;

    Bls12381Fq_rawAdd(r->longVal, a->longVal, b->longVal);
}

void Bls12381Fq_add(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    if (a->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_LONG)
        {
            if (a->type & Bls12381Fq_MONTGOMERY)
            {
                if (b->type & Bls12381Fq_MONTGOMERY)
                {
                    add_l1ml2m(r, a, b);
                }
                else
                {
                    add_l1ml2n(r, a, b);
                }
            }
            else
            {
                if (b->type & Bls12381Fq_MONTGOMERY)
                {
                    add_l1nl2m(r, a, b);
                }
                else
                {
                    add_l1nl2n(r, a, b);
                }
            }
        }
        else if (a->type & Bls12381Fq_MONTGOMERY)
        {
            if (b->type & Bls12381Fq_MONTGOMERY)
            {
                add_l1ms2m(r, a, b);
            }
            else
            {
                add_l1ms2n(r, a, b);
            }
        }
        else
        {
            add_l1ns2(r, a, b);
        }
    }
    else if (b->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_MONTGOMERY)
        {
            if (a->type & Bls12381Fq_MONTGOMERY)
            {
               add_s1ml2m(r, a, b);
            }
            else
            {
               add_s1nl2m(r, a, b);
            }
        }
        else
        {
            add_s1l2n(r, a, b);
        }
    }
    else
    {
        add_s1s2(r, a, b);
    }
}

int Bls12381Fq_isTrue(PBls12381FqElement pE)
{
    int result;

    if (pE->type & Bls12381Fq_LONG)
    {
        result = !Bls12381Fq_rawIsZero(pE->longVal);
    }
    else
    {
        result = pE->shortVal != 0;
    }

    return result;
}

int Bls12381Fq_longNeg(PBls12381FqElement pE)
{
    if(Bls12381Fq_rawCmp(pE->longVal, Bls12381Fq_q.longVal) >= 0)
    {
       Bls12381Fq_longErr();
       return 0;
    }

    int64_t result = pE->longVal[0] - Bls12381Fq_q.longVal[0];

    int64_t is_long = (result >> 31) + 1;

    if(is_long)
    {
       Bls12381Fq_longErr();
       return 0;
    }

    return result;
}

int Bls12381Fq_longNormal(PBls12381FqElement pE)
{
    uint64_t is_long = 0;
    uint64_t result;

    result = pE->longVal[0];

    is_long = result >> 31;

    if (is_long)
    {
         return Bls12381Fq_longNeg(pE);
    }

    if (memcmp(&pE->longVal[1], zero, (sizeof(pE->longVal) - sizeof(pE->longVal[0]))))
    {
        return Bls12381Fq_longNeg(pE);
    }

    return result;
}

// Convert a 64 bit integer to a long format field element
int Bls12381Fq_toInt(PBls12381FqElement pE)
{
    int result;

    if (pE->type & Bls12381Fq_LONG)
    {
       if (pE->type & Bls12381Fq_MONTGOMERY)
       {
           Bls12381FqElement e_n;
           Bls12381Fq_toNormal(&e_n, pE);

           result = Bls12381Fq_longNormal(&e_n);
       }
       else
       {
           result = Bls12381Fq_longNormal(pE);
       }
    }
    else
    {
        result = pE->shortVal;
    }

    return result;
}

static inline int rlt_s1s2(PBls12381FqElement a, PBls12381FqElement b)
{
    return (a->shortVal < b->shortVal) ? 1 : 0;
}

static inline int rltRawL1L2(Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    int result = Bls12381Fq_rawCmp(pRawB, pRawA);

    return result > 0 ? 1 : 0;
}

static inline int rltl1l2_n1(Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    int result = Bls12381Fq_rawCmp(half, pRawB);

    if (result < 0)
    {
        return rltRawL1L2(pRawA, pRawB);
    }

     return 1;
}

static inline int rltl1l2_p1(Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    int result = Bls12381Fq_rawCmp(half, pRawB);

    if (result < 0)
    {
        return 0;
    }

    return rltRawL1L2(pRawA, pRawB);
}

static inline int rltL1L2(Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    int result = Bls12381Fq_rawCmp(half, pRawA);

    if (result < 0)
    {
        return rltl1l2_n1(pRawA, pRawB);
    }

    return rltl1l2_p1(pRawA, pRawB);
}

static inline int rlt_l1nl2n(PBls12381FqElement a, PBls12381FqElement b)
{
    return rltL1L2(a->longVal, b->longVal);
}

static inline int rlt_l1nl2m(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&b_n, b);

    return rltL1L2(a->longVal, b_n.longVal);
}

static inline int rlt_l1ml2m(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&a_n, a);
    Bls12381Fq_toNormal(&b_n, b);

    return rltL1L2(a_n.longVal, b_n.longVal);
}

static inline int rlt_l1ml2n(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement a_n;

    Bls12381Fq_toNormal(&a_n, a);

    return rltL1L2(a_n.longVal, b->longVal);
}

static inline int rlt_s1l2n(PBls12381FqElement a,PBls12381FqElement b)
{
    Bls12381FqElement a_n;

    Bls12381Fq_toLongNormal(&a_n,a);

    return rltL1L2(a_n.longVal, b->longVal);
}

static inline int rlt_l1ms2(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement a_n;
    Bls12381FqElement b_ln;

    Bls12381Fq_toLongNormal(&b_ln ,b);
    Bls12381Fq_toNormal(&a_n, a);

    return rltL1L2(a_n.longVal, b_ln.longVal);
}

static inline int rlt_s1l2m(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toLongNormal(&a_n, a);
    Bls12381Fq_toNormal(&b_n, b);

    return rltL1L2(a_n.longVal, b_n.longVal);
}

static inline int rlt_l1ns2(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement b_n;

    Bls12381Fq_toLongNormal(&b_n, b);

    return rltL1L2(a->longVal, b_n.longVal);
}

int32_t Bls12381Fq_rlt(PBls12381FqElement a, PBls12381FqElement b)
{
    int32_t result;

    if (a->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_LONG)
        {
            if (a->type & Bls12381Fq_MONTGOMERY)
            {
                if (b->type & Bls12381Fq_MONTGOMERY)
                {
                    result = rlt_l1ml2m(a, b);
                }
                else
                {
                    result = rlt_l1ml2n(a, b);
                }
            }
            else if (b->type & Bls12381Fq_MONTGOMERY)
            {
                result = rlt_l1nl2m(a, b);
            }
            else
            {
                result = rlt_l1nl2n(a, b);
            }
        }
        else if (a->type & Bls12381Fq_MONTGOMERY)
        {
            result = rlt_l1ms2(a, b);
        }
        else
        {
            result = rlt_l1ns2(a, b);
        }
    }
    else if (b->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_MONTGOMERY)
        {
            result = rlt_s1l2m(a,b);
        }
        else
        {
            result = rlt_s1l2n(a,b);
        }
    }
    else
    {
         result = rlt_s1s2(a, b);
    }

    return result;
}

void Bls12381Fq_lt(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->shortVal = Bls12381Fq_rlt(a, b);
    r->type = Bls12381Fq_SHORT;
}

void Bls12381Fq_geq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
   int32_t result = Bls12381Fq_rlt(a, b);
   result ^= 0x1;

   r->shortVal = result;
   r->type = Bls12381Fq_SHORT;
}

static inline int Bls12381Fq_rawSNeg(int64_t *r, int32_t a)
{
    *r = -(int64_t)a;

    return has_add32_overflow(*r);
}

void Bls12381Fq_neg(PBls12381FqElement r, PBls12381FqElement a)
{
    if (a->type & Bls12381Fq_LONG)
    {
        r->type = a->type;
        r->shortVal = a->shortVal;
        Bls12381Fq_rawNeg(r->longVal, a->longVal);
    }
    else
    {
        int64_t a_shortVal;

        int overflow = Bls12381Fq_rawSNeg(&a_shortVal, a->shortVal);

        if (overflow)
        {
            Bls12381Fq_rawCopyS2L(r->longVal, a_shortVal);
            r->type = Bls12381Fq_LONG;
            r->shortVal = 0;
        }
        else
        {
            r->type = Bls12381Fq_SHORT;
            r->shortVal = (int32_t)a_shortVal;
        }
    }
}

static inline int reqL1L2(Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    return Bls12381Fq_rawCmp(pRawB, pRawA) == 0;
}

static inline int req_s1s2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    return (a->shortVal == b->shortVal) ? 1 : 0;
}

static inline int req_l1nl2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    return reqL1L2(a->longVal, b->longVal);
}

static inline int req_l1nl2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement a_m;
    Bls12381Fq_toMontgomery(&a_m, a);

    return reqL1L2(a_m.longVal, b->longVal);
}

static inline int req_l1ml2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    return reqL1L2(a->longVal, b->longVal);
}

static inline int req_l1ml2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement b_m;
    Bls12381Fq_toMontgomery(&b_m, b);

    return reqL1L2(a->longVal, b_m.longVal);
}

static inline int req_s1l2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement a_n;
    Bls12381Fq_toLongNormal(&a_n, a);

    return reqL1L2(a_n.longVal, b->longVal);
}

static inline int req_l1ms2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement b_m;
    Bls12381Fq_toMontgomery(&b_m, b);

    return reqL1L2(a->longVal, b_m.longVal);
}

static inline int req_s1l2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement a_m;
    Bls12381Fq_toMontgomery(&a_m, a);

    return reqL1L2(a_m.longVal, b->longVal);
}

static inline int req_l1ns2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement b_n;
    Bls12381Fq_toLongNormal(&b_n, b);

    return reqL1L2(a->longVal, b_n.longVal);
}

// Compares two elements of any kind
int Bls12381Fq_req(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    int result;

    if (a->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_LONG)
        {
            if (a->type & Bls12381Fq_MONTGOMERY)
            {
                if (b->type & Bls12381Fq_MONTGOMERY)
                {
                    result = req_l1ml2m(r, a, b);
                }
                else
                {
                    result = req_l1ml2n(r, a, b);
                }
            }
            else if (b->type & Bls12381Fq_MONTGOMERY)
            {
                result = req_l1nl2m(r, a, b);
            }
            else
            {
                result = req_l1nl2n(r, a, b);
            }
        }
        else if (a->type & Bls12381Fq_MONTGOMERY)
        {
            result = req_l1ms2(r, a, b);
        }
        else
        {
            result = req_l1ns2(r, a, b);
        }
    }
    else if (b->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_MONTGOMERY)
        {
            result = req_s1l2m(r, a, b);
        }
        else
        {
            result = req_s1l2n(r, a, b);
        }
    }
    else
    {
         result = req_s1s2(r, a, b);
    }

    return result;
}

void Bls12381Fq_eq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->shortVal = Bls12381Fq_req(r, a, b);
    r->type = Bls12381Fq_SHORT;
}

void Bls12381Fq_neq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    int result = Bls12381Fq_req(r, a, b);

    r->shortVal = result ^ 0x1;
    r->type = Bls12381Fq_SHORT;
}

// Logical or between two elements
void Bls12381Fq_lor(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    int32_t is_true_a;

    if (a->type & Bls12381Fq_LONG)
    {
        is_true_a = !Bls12381Fq_rawIsZero(a->longVal);
    }
    else
    {
        is_true_a = a->shortVal ? 1 : 0;
    }

    int32_t is_true_b;

    if (b->type & Bls12381Fq_LONG)
    {
        is_true_b = !Bls12381Fq_rawIsZero(b->longVal);
    }
    else
    {
        is_true_b = b->shortVal ? 1 : 0;
    }

    r->shortVal = is_true_a | is_true_b;
    r->type = Bls12381Fq_SHORT;
}

void Bls12381Fq_lnot(PBls12381FqElement r, PBls12381FqElement a)
{
    if (a->type & Bls12381Fq_LONG)
    {
        r->shortVal = Bls12381Fq_rawIsZero(a->longVal);
    }
    else
    {
        r->shortVal = a->shortVal ? 0 : 1;
    }

    r->type = Bls12381Fq_SHORT;
}


static inline int rgt_s1s2(PBls12381FqElement a, PBls12381FqElement b)
{
    return (a->shortVal > b->shortVal) ? 1 : 0;
}

static inline int rgtRawL1L2(Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    int result = Bls12381Fq_rawCmp(pRawB, pRawA);

    return (result < 0) ? 1 : 0;
}

static inline int rgtl1l2_n1(Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    int result = Bls12381Fq_rawCmp(half, pRawB);

    if (result < 0)
    {
        return rgtRawL1L2(pRawA, pRawB);
    }
    return 0;
}

static inline int rgtl1l2_p1(Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    int result = Bls12381Fq_rawCmp(half, pRawB);

    if (result < 0)
    {
        return 1;
    }
    return rgtRawL1L2(pRawA, pRawB);
}

static inline int rgtL1L2(Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    int result = Bls12381Fq_rawCmp(half, pRawA);

    if (result < 0)
    {
        return rgtl1l2_n1(pRawA, pRawB);
    }

    return rgtl1l2_p1(pRawA, pRawB);
}

static inline int rgt_l1nl2n(PBls12381FqElement a, PBls12381FqElement b)
{
    return rgtL1L2(a->longVal, b->longVal);
}

static inline int rgt_l1nl2m(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement b_n;
    Bls12381Fq_toNormal(&b_n, b);

    return rgtL1L2(a->longVal, b_n.longVal);
}

static inline int rgt_l1ml2m(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&a_n, a);
    Bls12381Fq_toNormal(&b_n, b);

    return rgtL1L2(a_n.longVal, b_n.longVal);
}

static inline int rgt_l1ml2n(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement a_n;
    Bls12381Fq_toNormal(&a_n, a);

    return rgtL1L2(a_n.longVal, b->longVal);
}

static inline int rgt_s1l2n(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement a_n;
    Bls12381Fq_toLongNormal(&a_n, a);

    return rgtL1L2(a_n.longVal, b->longVal);
}

static inline int rgt_l1ms2(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&a_n, a);
    Bls12381Fq_toLongNormal(&b_n, b);

    return rgtL1L2(a_n.longVal, b_n.longVal);
}

static inline int rgt_s1l2m(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toLongNormal(&a_n, a);
    Bls12381Fq_toNormal(&b_n, b);

    return rgtL1L2(a_n.longVal, b_n.longVal);
}

static inline int rgt_l1ns2(PBls12381FqElement a, PBls12381FqElement b)
{
    Bls12381FqElement b_n;
    Bls12381Fq_toLongNormal(&b_n, b);

    return rgtL1L2(a->longVal, b_n.longVal);
}

int Bls12381Fq_rgt(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    int result = 0;

    if (a->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_LONG)
        {
            if (a->type & Bls12381Fq_MONTGOMERY)
            {
                if (b->type & Bls12381Fq_MONTGOMERY)
                {
                    result = rgt_l1ml2m(a, b);
                }
                else
                {
                    result = rgt_l1ml2n(a, b);
                }
            }
            else if (b->type & Bls12381Fq_MONTGOMERY)
            {
                result = rgt_l1nl2m(a, b);
            }
            else
            {
                result = rgt_l1nl2n(a, b);
            }
        }
        else if (a->type & Bls12381Fq_MONTGOMERY)
        {
            result = rgt_l1ms2(a, b);
        }
        else
        {
            result = rgt_l1ns2(a, b);
        }
    }
    else if (b->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_MONTGOMERY)
        {
            result = rgt_s1l2m(a, b);
        }
        else
        {
            result = rgt_s1l2n(a,b);
        }
    }
    else
    {
         result = rgt_s1s2(a, b);
    }

    return result;
}

void Bls12381Fq_gt(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->shortVal = Bls12381Fq_rgt(r, a, b);
    r->type = Bls12381Fq_SHORT;
}

void Bls12381Fq_leq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
   int32_t result = Bls12381Fq_rgt(r, a, b);
   result ^= 0x1;

   r->shortVal = result;
   r->type = Bls12381Fq_SHORT;
}

// Logical and between two elements
void Bls12381Fq_land(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    int32_t is_true_a;

    if (a->type & Bls12381Fq_LONG)
    {
        is_true_a = !Bls12381Fq_rawIsZero(a->longVal);
    }
    else
    {
        is_true_a = a->shortVal ? 1 : 0;
    }

    int32_t is_true_b;

    if (b->type & Bls12381Fq_LONG)
    {
        is_true_b = !Bls12381Fq_rawIsZero(b->longVal);
    }
    else
    {
        is_true_b = b->shortVal ? 1 : 0;
    }

    r->shortVal = is_true_a & is_true_b;
    r->type = Bls12381Fq_SHORT;
}

static inline void and_s1s2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    if (a->shortVal >= 0 && b->shortVal >= 0)
    {
        int32_t result = a->shortVal & b->shortVal;
        r->shortVal = result;
        r->type = Bls12381Fq_SHORT;
        return;
    }

    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toLongNormal(&a_n, a);
    Bls12381Fq_toLongNormal(&b_n, b);

    Bls12381Fq_rawAnd(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void and_l1nl2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;
    Bls12381Fq_rawAnd(r->longVal, a->longVal, b->longVal);
}

static inline void and_l1nl2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement b_n;
    Bls12381Fq_toNormal(&b_n, b);

    Bls12381Fq_rawAnd(r->longVal, a->longVal, b_n.longVal);
}

static inline void and_l1ml2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&a_n, a);
    Bls12381Fq_toNormal(&b_n, b);

    Bls12381Fq_rawAnd(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void and_l1ml2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381Fq_toNormal(&a_n, a);

    Bls12381Fq_rawAnd(r->longVal, a_n.longVal, b->longVal);
}

static inline void and_s1l2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;

    if (a->shortVal >= 0)
    {
        a_n = {0, 0, {(uint64_t)a->shortVal}};
    }
    else
    {
        Bls12381Fq_toLongNormal(&a_n, a);
    }

    Bls12381Fq_rawAnd(r->longVal, a_n.longVal, b->longVal);
}

static inline void and_l1ms2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&a_n, a);

    if (b->shortVal >= 0)
    {
        b_n = {0, 0, {(uint64_t)b->shortVal}};
    }
    else
    {
        Bls12381Fq_toLongNormal(&b_n, b);
    }

    Bls12381Fq_rawAnd(r->longVal, b_n.longVal, a_n.longVal);
}

static inline void and_s1l2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&b_n, b);

    if (a->shortVal >= 0)
    {
        a_n = {0, 0, {(uint64_t)a->shortVal}};
    }
    else
    {
        Bls12381Fq_toLongNormal(&a_n, a);
    }

    Bls12381Fq_rawAnd(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void and_l1ns2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement b_n;

    if (b->shortVal >= 0)
    {
        b_n = {0, 0, {(uint64_t)b->shortVal}};
    }
    else
    {
        Bls12381Fq_toLongNormal(&b_n, b);
    }

    Bls12381Fq_rawAnd(r->longVal, a->longVal, b_n.longVal);
}

// Ands two elements of any kind
void Bls12381Fq_band(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    if (a->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_LONG)
        {
            if (a->type & Bls12381Fq_MONTGOMERY)
            {
                if (b->type & Bls12381Fq_MONTGOMERY)
                {
                    and_l1ml2m(r, a, b);
                }
                else
                {
                    and_l1ml2n(r, a, b);
                }
            }
            else if (b->type & Bls12381Fq_MONTGOMERY)
            {
                and_l1nl2m(r, a, b);
            }
            else
            {
                and_l1nl2n(r, a, b);
            }
        }
        else if (a->type & Bls12381Fq_MONTGOMERY)
        {
            and_l1ms2(r, a, b);
        }
        else
        {
           and_l1ns2(r, a, b);
        }
    }
    else if (b->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_MONTGOMERY)
        {
            and_s1l2m(r, a, b);
        }
        else
        {
            and_s1l2n(r, a, b);
        }
    }
    else
    {
         and_s1s2(r, a, b);
    }
}

void Bls12381Fq_rawZero(Bls12381FqRawElement pRawResult)
{
    std::memset(pRawResult, 0, sizeof(Bls12381FqRawElement));
}

static inline void rawShl(Bls12381FqRawElement r, Bls12381FqRawElement a, uint64_t b)
{
    if (b == 0)
    {
        Bls12381Fq_rawCopy(r, a);
        return;
    }

    if (b >= 381)
    {
        Bls12381Fq_rawZero(r);
        return;
    }

    Bls12381Fq_rawShl(r, a, b);
}

static inline void rawShr(Bls12381FqRawElement r, Bls12381FqRawElement a, uint64_t b)
{
    if (b == 0)
    {
        Bls12381Fq_rawCopy(r, a);
        return;
    }

    if (b >= 381)
    {
        Bls12381Fq_rawZero(r);
        return;
    }

    Bls12381Fq_rawShr(r,a, b);
}

static inline void Bls12381Fq_setzero(PBls12381FqElement r)
{
    r->type = 0;
    r->shortVal = 0;
}

static inline void do_shlcl(PBls12381FqElement r, PBls12381FqElement a, uint64_t b)
{
    Bls12381FqElement a_long;
    Bls12381Fq_toLongNormal(&a_long, a);

    r->type = Bls12381Fq_LONG;
    rawShl(r->longVal, a_long.longVal, b);
}

static inline void do_shlln(PBls12381FqElement r, PBls12381FqElement a, uint64_t b)
{
    r->type = Bls12381Fq_LONG;
    rawShl(r->longVal, a->longVal, b);
}

static inline void do_shl(PBls12381FqElement r, PBls12381FqElement a, uint64_t b)
{
    if (a->type & Bls12381Fq_LONG)
    {
        if (a->type == Bls12381Fq_LONGMONTGOMERY)
        {
            Bls12381FqElement a_long;
            Bls12381Fq_toNormal(&a_long, a);

            do_shlln(r, &a_long, b);
        }
        else
        {
            do_shlln(r, a, b);
        }
    }
    else
    {
        int64_t a_shortVal = a->shortVal;

        if (a_shortVal == 0)
        {
            Bls12381Fq_setzero(r);
        }
        else if (a_shortVal < 0)
        {
            do_shlcl(r, a, b);
        }
        else if(b >= 31)
        {
            do_shlcl(r, a, b);
        }
        else
        {
            a_shortVal <<= b;

            const uint64_t a_is_over_short = a_shortVal >> 31;

            if (a_is_over_short)
            {
                do_shlcl(r, a, b);
            }
            else
            {
                r->type = Bls12381Fq_SHORT;
                r->shortVal = a_shortVal;
            }
        }
    }
}

static inline void do_shrln(PBls12381FqElement r, PBls12381FqElement a, uint64_t b)
{
    r->type = Bls12381Fq_LONG;
    rawShr(r->longVal, a->longVal, b);
}

static inline void do_shrl(PBls12381FqElement r, PBls12381FqElement a, uint64_t b)
{
    if (a->type == Bls12381Fq_LONGMONTGOMERY)
    {
        Bls12381FqElement a_long;
        Bls12381Fq_toNormal(&a_long, a);

        do_shrln(r, &a_long, b);
    }
    else
    {
        do_shrln(r, a, b);
    }
}

static inline void do_shr(PBls12381FqElement r, PBls12381FqElement a, uint64_t b)
{
    if (a->type & Bls12381Fq_LONG)
    {
        do_shrl(r, a, b);
    }
    else
    {
        int64_t a_shortVal = a->shortVal;

        if (a_shortVal == 0)
        {
            Bls12381Fq_setzero(r);
        }
        else if (a_shortVal < 0)
        {
            Bls12381FqElement a_long;
            Bls12381Fq_toLongNormal(&a_long, a);

            do_shrl(r, &a_long, b);
        }
        else if(b >= 31)
        {
            Bls12381Fq_setzero(r);
        }
        else
        {
            a_shortVal >>= b;

            r->shortVal = a_shortVal;
            r->type = Bls12381Fq_SHORT;
        }
    }
}

static inline void Bls12381Fq_shr_big_shift(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    static Bls12381FqRawElement max_shift = {381};

    Bls12381FqRawElement shift;

    Bls12381Fq_rawSubRegular(shift, Bls12381Fq_q.longVal, b->longVal);

    if (Bls12381Fq_rawCmp(shift, max_shift) >= 0)
    {
        Bls12381Fq_setzero(r);
    }
    else
    {
        do_shl(r, a, shift[0]);
    }
}

static inline void Bls12381Fq_shr_long(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    static Bls12381FqRawElement max_shift = {381};

    if (Bls12381Fq_rawCmp(b->longVal, max_shift) >= 0)
    {
        Bls12381Fq_shr_big_shift(r, a, b);
    }
    else
    {
        do_shr(r, a, b->longVal[0]);
    }
}

void Bls12381Fq_shr(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    if (b->type & Bls12381Fq_LONG)
    {
        if (b->type == Bls12381Fq_LONGMONTGOMERY)
        {
            Bls12381FqElement b_long;
            Bls12381Fq_toNormal(&b_long, b);

            Bls12381Fq_shr_long(r, a, &b_long);
        }
        else
        {
            Bls12381Fq_shr_long(r, a, b);
        }
    }
    else
    {
        int64_t b_shortVal = b->shortVal;

        if (b_shortVal < 0)
        {
            b_shortVal = -b_shortVal;

            if (b_shortVal >= 381)
            {
                Bls12381Fq_setzero(r);
            }
            else
            {
                do_shl(r, a, b_shortVal);
            }
        }
        else if (b_shortVal >= 381)
        {
            Bls12381Fq_setzero(r);
        }
        else
        {
            do_shr(r, a, b_shortVal);
        }
    }
}

static inline void Bls12381Fq_shl_big_shift(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    static Bls12381FqRawElement max_shift = {381};

    Bls12381FqRawElement shift;

    Bls12381Fq_rawSubRegular(shift, Bls12381Fq_q.longVal, b->longVal);

    if (Bls12381Fq_rawCmp(shift, max_shift) >= 0)
    {
        Bls12381Fq_setzero(r);
    }
    else
    {
        do_shr(r, a, shift[0]);
    }
}

static inline void Bls12381Fq_shl_long(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    static Bls12381FqRawElement max_shift = {381};

    if (Bls12381Fq_rawCmp(b->longVal, max_shift) >= 0)
    {
        Bls12381Fq_shl_big_shift(r, a, b);
    }
    else
    {
        do_shl(r, a, b->longVal[0]);
    }
}

void Bls12381Fq_shl(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    if (b->type & Bls12381Fq_LONG)
    {
        if (b->type == Bls12381Fq_LONGMONTGOMERY)
        {
            Bls12381FqElement b_long;
            Bls12381Fq_toNormal(&b_long, b);

            Bls12381Fq_shl_long(r, a, &b_long);
        }
        else
        {
            Bls12381Fq_shl_long(r, a, b);
        }
    }
    else
    {
        int64_t b_shortVal = b->shortVal;

        if (b_shortVal < 0)
        {
            b_shortVal = -b_shortVal;

            if (b_shortVal >= 381)
            {
                Bls12381Fq_setzero(r);
            }
            else
            {
                do_shr(r, a, b_shortVal);
            }
        }
        else if (b_shortVal >= 381)
        {
            Bls12381Fq_setzero(r);
        }
        else
        {
            do_shl(r, a, b_shortVal);
        }
    }
}

void Bls12381Fq_square(PBls12381FqElement r, PBls12381FqElement a)
{
    if (a->type & Bls12381Fq_LONG)
    {
        if (a->type == Bls12381Fq_LONGMONTGOMERY)
        {
            r->type = Bls12381Fq_LONGMONTGOMERY;
            Bls12381Fq_rawMSquare(r->longVal, a->longVal);
        }
        else
        {
            r->type = Bls12381Fq_LONGMONTGOMERY;
            Bls12381Fq_rawMSquare(r->longVal, a->longVal);
            Bls12381Fq_rawMMul(r->longVal, r->longVal, Bls12381Fq_R3.longVal);
        }
    }
    else
    {
        int64_t result;

        int overflow = Bls12381Fq_rawSMul(&result, a->shortVal, a->shortVal);

        if (overflow)
        {
            Bls12381Fq_rawCopyS2L(r->longVal, result);
            r->type = Bls12381Fq_LONG;
            r->shortVal = 0;
        }
        else
        {
            // done the same way as in intel asm implementation
            r->shortVal = (int32_t)result;
            r->type = Bls12381Fq_SHORT;
            //

            Bls12381Fq_rawCopyS2L(r->longVal, result);
            r->type = Bls12381Fq_LONG;
            r->shortVal = 0;
        }
    }
}

static inline void or_s1s2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    if (a->shortVal >= 0 && b->shortVal >= 0)
    {
        r->shortVal = a->shortVal | b->shortVal;
        r->type = Bls12381Fq_SHORT;
        return;
    }

    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toLongNormal(&a_n, a);
    Bls12381Fq_toLongNormal(&b_n, b);

    Bls12381Fq_rawOr(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void or_s1l2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&b_n, b);

    if (a->shortVal >= 0)
    {
        a_n = {0, 0, {(uint64_t)a->shortVal}};
    }
    else
    {
        Bls12381Fq_toLongNormal(&a_n, a);
    }

    Bls12381Fq_rawOr(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void or_s1l2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;

    if (a->shortVal >= 0)
    {
        a_n = {0, 0, {(uint64_t)a->shortVal}};
    }
    else
    {
        Bls12381Fq_toLongNormal(&a_n, a);
    }

    Bls12381Fq_rawOr(r->longVal, a_n.longVal, b->longVal);
}

static inline void or_l1ns2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement b_n;

    if (b->shortVal >= 0)
    {
        b_n = {0, 0, {(uint64_t)b->shortVal}};
    }
    else
    {
        Bls12381Fq_toLongNormal(&b_n, b);
    }

    Bls12381Fq_rawOr(r->longVal, a->longVal, b_n.longVal);
}

static inline void or_l1ms2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&a_n, a);

    if (b->shortVal >= 0)
    {
        b_n = {0, 0, {(uint64_t)b->shortVal}};
    }
    else
    {
        Bls12381Fq_toLongNormal(&b_n, b);
    }

    Bls12381Fq_rawOr(r->longVal, b_n.longVal, a_n.longVal);
}

static inline void or_l1nl2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;
    Bls12381Fq_rawOr(r->longVal, a->longVal, b->longVal);
}

static inline void or_l1nl2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement b_n;
    Bls12381Fq_toNormal(&b_n, b);

    Bls12381Fq_rawOr(r->longVal, a->longVal, b_n.longVal);
}

static inline void or_l1ml2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381Fq_toNormal(&a_n, a);

    Bls12381Fq_rawOr(r->longVal, a_n.longVal, b->longVal);
}

static inline void or_l1ml2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&a_n, a);
    Bls12381Fq_toNormal(&b_n, b);

    Bls12381Fq_rawOr(r->longVal, a_n.longVal, b_n.longVal);
}


void Bls12381Fq_bor(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    if (a->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_LONG)
        {
            if (a->type & Bls12381Fq_MONTGOMERY)
            {
                if (b->type & Bls12381Fq_MONTGOMERY)
                {
                    or_l1ml2m(r, a, b);
                }
                else
                {
                    or_l1ml2n(r, a, b);
                }
            }
            else if (b->type & Bls12381Fq_MONTGOMERY)
            {
                or_l1nl2m(r, a, b);
            }
            else
            {
                or_l1nl2n(r, a, b);
            }
        }
        else if (a->type & Bls12381Fq_MONTGOMERY)
        {
            or_l1ms2(r, a, b);
        }
        else
        {
           or_l1ns2(r, a, b);
        }
    }
    else if (b->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_MONTGOMERY)
        {
            or_s1l2m(r, a, b);
        }
        else
        {
            or_s1l2n(r, a, b);
        }
    }
    else
    {
         or_s1s2(r, a, b);
    }
}

static inline void xor_s1s2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    if (a->shortVal >= 0 && b->shortVal >= 0)
    {
        r->shortVal = a->shortVal ^ b->shortVal;
        r->type = Bls12381Fq_SHORT;
        return;
    }

    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toLongNormal(&a_n, a);
    Bls12381Fq_toLongNormal(&b_n, b);

    Bls12381Fq_rawXor(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void xor_s1l2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;

    if (a->shortVal >= 0)
    {
        a_n = {0, 0, {(uint64_t)a->shortVal}};
    }
    else
    {
        Bls12381Fq_toLongNormal(&a_n, a);
    }

    Bls12381Fq_rawXor(r->longVal, a_n.longVal, b->longVal);
}

static inline void xor_s1l2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&b_n, b);

    if (a->shortVal >= 0)
    {
        a_n = {0, 0, {(uint64_t)a->shortVal}};
    }
    else
    {
        Bls12381Fq_toLongNormal(&a_n, a);
    }

    Bls12381Fq_rawXor(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void xor_l1ns2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement b_n;

    if (b->shortVal >= 0)
    {
        b_n = {0, 0, {(uint64_t)b->shortVal}};
    }
    else
    {
        Bls12381Fq_toLongNormal(&b_n, b);
    }

    Bls12381Fq_rawXor(r->longVal, a->longVal, b_n.longVal);
}

static inline void xor_l1ms2(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&a_n, a);

    if (b->shortVal >= 0)
    {
        b_n = {0, 0, {(uint64_t)b->shortVal}};
    }
    else
    {
        Bls12381Fq_toLongNormal(&b_n, b);
    }

    Bls12381Fq_rawXor(r->longVal, b_n.longVal, a_n.longVal);
}

static inline void xor_l1nl2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;
    Bls12381Fq_rawXor(r->longVal, a->longVal, b->longVal);
}

static inline void xor_l1nl2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement b_n;
    Bls12381Fq_toNormal(&b_n, b);

    Bls12381Fq_rawXor(r->longVal, a->longVal, b_n.longVal);
}

static inline void xor_l1ml2n(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381Fq_toNormal(&a_n, a);

    Bls12381Fq_rawXor(r->longVal, a_n.longVal, b->longVal);
}

static inline void xor_l1ml2m(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    r->type = Bls12381Fq_LONG;

    Bls12381FqElement a_n;
    Bls12381FqElement b_n;

    Bls12381Fq_toNormal(&a_n, a);
    Bls12381Fq_toNormal(&b_n, b);

    Bls12381Fq_rawXor(r->longVal, a_n.longVal, b_n.longVal);
}

void Bls12381Fq_bxor(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b)
{
    if (a->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_LONG)
        {
            if (a->type & Bls12381Fq_MONTGOMERY)
            {
                if (b->type & Bls12381Fq_MONTGOMERY)
                {
                    xor_l1ml2m(r, a, b);
                }
                else
                {
                    xor_l1ml2n(r, a, b);
                }
            }
            else if (b->type & Bls12381Fq_MONTGOMERY)
            {
                xor_l1nl2m(r, a, b);
            }
            else
            {
                xor_l1nl2n(r, a, b);
            }
        }
        else if (a->type & Bls12381Fq_MONTGOMERY)
        {
            xor_l1ms2(r, a, b);
        }
        else
        {
           xor_l1ns2(r, a, b);
        }
    }
    else if (b->type & Bls12381Fq_LONG)
    {
        if (b->type & Bls12381Fq_MONTGOMERY)
        {
            xor_s1l2m(r, a, b);
        }
        else
        {
            xor_s1l2n(r, a, b);
        }
    }
    else
    {
         xor_s1s2(r, a, b);
    }
}

void Bls12381Fq_bnot(PBls12381FqElement r, PBls12381FqElement a)
{
    r->type = Bls12381Fq_LONG;

    if (a->type == Bls12381Fq_LONG)
    {
        if (a->type & Bls12381Fq_MONTGOMERY)
        {
            Bls12381FqElement a_n;
            Bls12381Fq_toNormal(&a_n, a);

            Bls12381Fq_rawNot(r->longVal, a_n.longVal);
        }
        else
        {
            Bls12381Fq_rawNot(r->longVal, a->longVal);
        }
    }
    else
    {
        Bls12381FqElement a_n;
        Bls12381Fq_toLongNormal(&a_n, a);

        Bls12381Fq_rawNot(r->longVal, a_n.longVal);
    }
}
