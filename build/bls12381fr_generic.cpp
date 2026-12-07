#include "bls12381fr.hpp"
#include <cstdint>
#include <cstring>
#include <cassert>

Bls12381FrElement Bls12381Fr_q  = {0, 0x80000000, {0xffffffff00000001,0x53bda402fffe5bfe,0x3339d80809a1d805,0x73eda753299d7d48}};
Bls12381FrElement Bls12381Fr_R2 = {0, 0x80000000, {0xc999e990f3f29c6d,0x2b6cedcb87925c23,0x05d314967254398f,0x0748d9d99f59ff11}};
Bls12381FrElement Bls12381Fr_R3 = {0, 0x80000000, {0xc62c1807439b73af,0x1b3e0d188cf06990,0x73d13c71c7b5f418,0x6e2a5bb9c8db33e9}};

static Bls12381FrRawElement half = {0x7fffffff80000000,0xa9ded2017fff2dff,0x199cec0404d0ec02,0x39f6d3a994cebea4};
static Bls12381FrRawElement zero = {0};


void Bls12381Fr_copy(PBls12381FrElement r, const PBls12381FrElement a)
{
    *r = *a;
}

void Bls12381Fr_toNormal(PBls12381FrElement r, PBls12381FrElement a)
{
    if (a->type == Bls12381Fr_LONGMONTGOMERY)
    {
        r->type = Bls12381Fr_LONG;
        Bls12381Fr_rawFromMontgomery(r->longVal, a->longVal);
    }
    else
    {
        Bls12381Fr_copy(r, a);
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

static inline int Bls12381Fr_rawSMul(int64_t *r, int32_t a, int32_t b)
{
    *r = (int64_t)a * b;

    return has_mul32_overflow(*r);
}

static inline void mul_s1s2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    int64_t result;

    int overflow = Bls12381Fr_rawSMul(&result, a->shortVal, b->shortVal);

    if (overflow)
    {
        Bls12381Fr_rawCopyS2L(r->longVal, result);
        r->type = Bls12381Fr_LONG;
        r->shortVal = 0;
    }
    else
    {
        // done the same way as in intel asm implementation
        r->shortVal = (int32_t)result;
        r->type = Bls12381Fr_SHORT;
        //

        Bls12381Fr_rawCopyS2L(r->longVal, result);
        r->type = Bls12381Fr_LONG;
        r->shortVal = 0;
    }
}

static inline void mul_l1nl2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381Fr_rawMMul(r->longVal, a->longVal, b->longVal);
    Bls12381Fr_rawMMul(r->longVal, r->longVal, Bls12381Fr_R3.longVal);
}

static inline void mul_l1nl2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;
    Bls12381Fr_rawMMul(r->longVal, a->longVal, b->longVal);
}

static inline void mul_l1ml2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;
    Bls12381Fr_rawMMul(r->longVal, a->longVal, b->longVal);
}

static inline void mul_l1ml2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;
    Bls12381Fr_rawMMul(r->longVal, a->longVal, b->longVal);
}

static inline void mul_l1ns2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    if (b->shortVal < 0)
    {
        int64_t b_shortVal = b->shortVal;
        Bls12381Fr_rawMMul1(r->longVal, a->longVal, -b_shortVal);
        Bls12381Fr_rawNeg(r->longVal, r->longVal);
    }
    else
    {
        Bls12381Fr_rawMMul1(r->longVal, a->longVal, b->shortVal);
    }

    Bls12381Fr_rawMMul(r->longVal, r->longVal, Bls12381Fr_R3.longVal);
}

static inline void mul_s1nl2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    if (a->shortVal < 0)
    {
        int64_t a_shortVal = a->shortVal;
        Bls12381Fr_rawMMul1(r->longVal, b->longVal, -a_shortVal);
        Bls12381Fr_rawNeg(r->longVal, r->longVal);
    }
    else
    {
        Bls12381Fr_rawMMul1(r->longVal, b->longVal, a->shortVal);
    }

    Bls12381Fr_rawMMul(r->longVal, r->longVal, Bls12381Fr_R3.longVal);
}

static inline void mul_l1ms2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    if (b->shortVal < 0)
    {
        int64_t b_shortVal = b->shortVal;
        Bls12381Fr_rawMMul1(r->longVal, a->longVal, -b_shortVal);
        Bls12381Fr_rawNeg(r->longVal, r->longVal);
    }
    else
    {
        Bls12381Fr_rawMMul1(r->longVal, a->longVal, b->shortVal);
    }
}

static inline void mul_s1nl2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    if (a->shortVal < 0)
    {
        int64_t a_shortVal = a->shortVal;
        Bls12381Fr_rawMMul1(r->longVal, b->longVal, -a_shortVal);
        Bls12381Fr_rawNeg(r->longVal, r->longVal);
    }
    else
    {
        Bls12381Fr_rawMMul1(r->longVal, b->longVal, a->shortVal);
    }
}

static inline void mul_l1ns2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;
    Bls12381Fr_rawMMul(r->longVal, a->longVal, b->longVal);
}

static inline void mul_l1ms2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;
    Bls12381Fr_rawMMul(r->longVal, a->longVal, b->longVal);
}

static inline void mul_s1ml2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;
    Bls12381Fr_rawMMul(r->longVal, a->longVal, b->longVal);
}

static inline void mul_s1ml2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;
    Bls12381Fr_rawMMul(r->longVal, a->longVal, b->longVal);
}

void Bls12381Fr_mul(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    if (a->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_LONG)
        {
            if (a->type & Bls12381Fr_MONTGOMERY)
            {
                if (b->type & Bls12381Fr_MONTGOMERY)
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
                if (b->type & Bls12381Fr_MONTGOMERY)
                {
                    mul_l1nl2m(r, a, b);
                }
                else
                {
                    mul_l1nl2n(r, a, b);
                }
            }
        }
        else if (a->type & Bls12381Fr_MONTGOMERY)
        {
            if (b->type & Bls12381Fr_MONTGOMERY)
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
            if (b->type & Bls12381Fr_MONTGOMERY)
            {
                mul_l1ns2m(r, a, b);
            }
            else
            {
                mul_l1ns2n(r, a, b);
            }
        }
    }
    else if (b->type & Bls12381Fr_LONG)
    {
        if (a->type & Bls12381Fr_MONTGOMERY)
        {
            if (b->type & Bls12381Fr_MONTGOMERY)
            {
                mul_s1ml2m(r, a, b);
            }
            else
            {
                mul_s1ml2n(r,a, b);
            }
        }
        else if (b->type & Bls12381Fr_MONTGOMERY)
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

void Bls12381Fr_toLongNormal(PBls12381FrElement r, PBls12381FrElement a)
{
    if (a->type & Bls12381Fr_LONG)
    {
        if (a->type & Bls12381Fr_MONTGOMERY)
        {
            Bls12381Fr_rawFromMontgomery(r->longVal, a->longVal);
            r->type = Bls12381Fr_LONG;
        }
        else
        {
            Bls12381Fr_copy(r, a);
        }
    }
    else
    {
        Bls12381Fr_rawCopyS2L(r->longVal, a->shortVal);
        r->type = Bls12381Fr_LONG;
        r->shortVal = 0;
    }
}

void Bls12381Fr_toMontgomery(PBls12381FrElement r, PBls12381FrElement a)
{
    if (a->type & Bls12381Fr_MONTGOMERY)
    {
        Bls12381Fr_copy(r, a);
    }
    else if (a->type & Bls12381Fr_LONG)
    {
        r->shortVal = a->shortVal;

        Bls12381Fr_rawMMul(r->longVal, a->longVal, Bls12381Fr_R2.longVal);

        r->type = Bls12381Fr_LONGMONTGOMERY;
    }
    else if (a->shortVal < 0)
    {
        int64_t a_shortVal = a->shortVal;
       Bls12381Fr_rawMMul1(r->longVal, Bls12381Fr_R2.longVal, -a_shortVal);
       Bls12381Fr_rawNeg(r->longVal, r->longVal);

       r->type = Bls12381Fr_SHORTMONTGOMERY;
    }
    else
    {
        Bls12381Fr_rawMMul1(r->longVal, Bls12381Fr_R2.longVal, a->shortVal);

        r->type = Bls12381Fr_SHORTMONTGOMERY;
    }
}

void Bls12381Fr_copyn(PBls12381FrElement r, PBls12381FrElement a, int n)
{
    std::memcpy(r, a, n * sizeof(Bls12381FrElement));
}

static inline int has_add32_overflow(int64_t val)
{
    int64_t signs = (val >> 31) & 0x3;

    return signs == 1 || signs == 2;
}

static inline int Bls12381Fr_rawSSub(int64_t *r, int32_t a, int32_t b)
{
    *r = (int64_t)a - b;

    return has_add32_overflow(*r);
}

static inline void sub_s1s2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    int64_t diff;

    int overflow = Bls12381Fr_rawSSub(&diff, a->shortVal, b->shortVal);

    if (overflow)
    {
        Bls12381Fr_rawCopyS2L(r->longVal, diff);
        r->type = Bls12381Fr_LONG;
        r->shortVal = 0;
    }
    else
    {
        r->type = Bls12381Fr_SHORT;
        r->shortVal = (int32_t)diff;
    }
}

static inline void sub_l1nl2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381Fr_rawSub(r->longVal, a->longVal, b->longVal);
}

static inline void sub_l1nl2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381FrElement a_m;
    Bls12381Fr_toMontgomery(&a_m, a);

    Bls12381Fr_rawSub(r->longVal, a_m.longVal, b->longVal);
}

static inline void sub_l1ml2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381Fr_rawSub(r->longVal, a->longVal, b->longVal);
}

static inline void sub_l1ml2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381FrElement b_m;
    Bls12381Fr_toMontgomery(&b_m, b);

    Bls12381Fr_rawSub(r->longVal, a->longVal, b_m.longVal);
}

static inline void sub_s1l2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    if (a->shortVal >= 0)
    {
        Bls12381Fr_rawSubSL(r->longVal, a->shortVal, b->longVal);
    }
    else
    {
        int64_t a_shortVal = a->shortVal;
        Bls12381Fr_rawNegLS(r->longVal, b->longVal, -a_shortVal);
    }
}

static inline void sub_l1ms2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381FrElement b_m;
    Bls12381Fr_toMontgomery(&b_m, b);

    Bls12381Fr_rawSub(r->longVal, a->longVal, b_m.longVal);
}

static inline void sub_s1nl2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381FrElement a_m;
    Bls12381Fr_toMontgomery(&a_m, a);

    Bls12381Fr_rawSub(r->longVal, a_m.longVal, b->longVal);
}

static inline void sub_l1ns2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    if (b->shortVal < 0)
    {
        int64_t b_shortVal = b->shortVal;
        Bls12381Fr_rawAddLS(r->longVal, a->longVal, -b_shortVal);
    }
    else
    {
        Bls12381Fr_rawSubLS(r->longVal, a->longVal, b->shortVal);
    }
}

static inline void sub_l1ms2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381Fr_rawSub(r->longVal, a->longVal, b->longVal);
}

static inline void sub_s1ml2m(PBls12381FrElement r,PBls12381FrElement a,PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381Fr_rawSub(r->longVal, a->longVal, b->longVal);
}

void Bls12381Fr_sub(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    if (a->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_LONG)
        {
            if (a->type & Bls12381Fr_MONTGOMERY)
            {
                if (b->type & Bls12381Fr_MONTGOMERY)
                {
                    sub_l1ml2m(r, a, b);
                }
                else
                {
                    sub_l1ml2n(r, a, b);
                }
            }
            else if (b->type & Bls12381Fr_MONTGOMERY)
            {
                sub_l1nl2m(r, a, b);
            }
            else
            {
                sub_l1nl2n(r, a, b);
            }
        }
        else if (a->type & Bls12381Fr_MONTGOMERY)
        {
            if (b->type & Bls12381Fr_MONTGOMERY)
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
    else if (b->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_MONTGOMERY)
        {
            if (a->type & Bls12381Fr_MONTGOMERY)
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

static inline int Bls12381Fr_rawSAdd(int64_t *r, int32_t a, int32_t b)
{
    *r = (int64_t)a + b;

    return has_add32_overflow(*r);
}

static inline void add_s1s2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    int64_t sum;

    int overflow = Bls12381Fr_rawSAdd(&sum, a->shortVal, b->shortVal);

    if (overflow)
    {
        Bls12381Fr_rawCopyS2L(r->longVal, sum);
        r->type = Bls12381Fr_LONG;
        r->shortVal = 0;
    }
    else
    {
        r->type = Bls12381Fr_SHORT;
        r->shortVal = (int32_t)sum;
    }
}

static inline void add_l1nl2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381Fr_rawAdd(r->longVal, a->longVal, b->longVal);
}

static inline void add_l1nl2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381FrElement a_m;
    Bls12381Fr_toMontgomery(&a_m, a);

    Bls12381Fr_rawAdd(r->longVal, a_m.longVal, b->longVal);
}

static inline void add_l1ml2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;
    Bls12381Fr_rawAdd(r->longVal, a->longVal, b->longVal);
}

static inline void add_l1ml2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381FrElement b_m;
    Bls12381Fr_toMontgomery(&b_m, b);

    Bls12381Fr_rawAdd(r->longVal, a->longVal, b_m.longVal);
}

static inline void add_s1l2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    if (a->shortVal >= 0)
    {
        Bls12381Fr_rawAddLS(r->longVal, b->longVal, a->shortVal);
    }
    else
    {
        int64_t a_shortVal = a->shortVal;
        Bls12381Fr_rawSubLS(r->longVal, b->longVal, -a_shortVal);
    }
}

static inline void add_l1ms2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement b_m;

    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381Fr_toMontgomery(&b_m, b);

    Bls12381Fr_rawAdd(r->longVal, a->longVal, b_m.longVal);
}

static inline void add_s1nl2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381FrElement m_a;
    Bls12381Fr_toMontgomery(&m_a, a);

    Bls12381Fr_rawAdd(r->longVal, m_a.longVal, b->longVal);
}

static inline void add_l1ns2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    if (b->shortVal >= 0)
    {
        Bls12381Fr_rawAddLS(r->longVal, a->longVal, b->shortVal);
    }
    else
    {
        int64_t b_shortVal = b->shortVal;
        Bls12381Fr_rawSubLS(r->longVal, a->longVal, -b_shortVal);
    }
}

static inline void add_l1ms2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381Fr_rawAdd(r->longVal, a->longVal, b->longVal);
}

static inline void add_s1ml2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONGMONTGOMERY;

    Bls12381Fr_rawAdd(r->longVal, a->longVal, b->longVal);
}

void Bls12381Fr_add(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    if (a->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_LONG)
        {
            if (a->type & Bls12381Fr_MONTGOMERY)
            {
                if (b->type & Bls12381Fr_MONTGOMERY)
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
                if (b->type & Bls12381Fr_MONTGOMERY)
                {
                    add_l1nl2m(r, a, b);
                }
                else
                {
                    add_l1nl2n(r, a, b);
                }
            }
        }
        else if (a->type & Bls12381Fr_MONTGOMERY)
        {
            if (b->type & Bls12381Fr_MONTGOMERY)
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
    else if (b->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_MONTGOMERY)
        {
            if (a->type & Bls12381Fr_MONTGOMERY)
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

int Bls12381Fr_isTrue(PBls12381FrElement pE)
{
    int result;

    if (pE->type & Bls12381Fr_LONG)
    {
        result = !Bls12381Fr_rawIsZero(pE->longVal);
    }
    else
    {
        result = pE->shortVal != 0;
    }

    return result;
}

int Bls12381Fr_longNeg(PBls12381FrElement pE)
{
    if(Bls12381Fr_rawCmp(pE->longVal, Bls12381Fr_q.longVal) >= 0)
    {
       Bls12381Fr_longErr();
       return 0;
    }

    int64_t result = pE->longVal[0] - Bls12381Fr_q.longVal[0];

    int64_t is_long = (result >> 31) + 1;

    if(is_long)
    {
       Bls12381Fr_longErr();
       return 0;
    }

    return result;
}

int Bls12381Fr_longNormal(PBls12381FrElement pE)
{
    uint64_t is_long = 0;
    uint64_t result;

    result = pE->longVal[0];

    is_long = result >> 31;

    if (is_long)
    {
         return Bls12381Fr_longNeg(pE);
    }

    if (memcmp(&pE->longVal[1], zero, (sizeof(pE->longVal) - sizeof(pE->longVal[0]))))
    {
        return Bls12381Fr_longNeg(pE);
    }

    return result;
}

// Convert a 64 bit integer to a long format field element
int Bls12381Fr_toInt(PBls12381FrElement pE)
{
    int result;

    if (pE->type & Bls12381Fr_LONG)
    {
       if (pE->type & Bls12381Fr_MONTGOMERY)
       {
           Bls12381FrElement e_n;
           Bls12381Fr_toNormal(&e_n, pE);

           result = Bls12381Fr_longNormal(&e_n);
       }
       else
       {
           result = Bls12381Fr_longNormal(pE);
       }
    }
    else
    {
        result = pE->shortVal;
    }

    return result;
}

static inline int rlt_s1s2(PBls12381FrElement a, PBls12381FrElement b)
{
    return (a->shortVal < b->shortVal) ? 1 : 0;
}

static inline int rltRawL1L2(Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    int result = Bls12381Fr_rawCmp(pRawB, pRawA);

    return result > 0 ? 1 : 0;
}

static inline int rltl1l2_n1(Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    int result = Bls12381Fr_rawCmp(half, pRawB);

    if (result < 0)
    {
        return rltRawL1L2(pRawA, pRawB);
    }

     return 1;
}

static inline int rltl1l2_p1(Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    int result = Bls12381Fr_rawCmp(half, pRawB);

    if (result < 0)
    {
        return 0;
    }

    return rltRawL1L2(pRawA, pRawB);
}

static inline int rltL1L2(Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    int result = Bls12381Fr_rawCmp(half, pRawA);

    if (result < 0)
    {
        return rltl1l2_n1(pRawA, pRawB);
    }

    return rltl1l2_p1(pRawA, pRawB);
}

static inline int rlt_l1nl2n(PBls12381FrElement a, PBls12381FrElement b)
{
    return rltL1L2(a->longVal, b->longVal);
}

static inline int rlt_l1nl2m(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&b_n, b);

    return rltL1L2(a->longVal, b_n.longVal);
}

static inline int rlt_l1ml2m(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&a_n, a);
    Bls12381Fr_toNormal(&b_n, b);

    return rltL1L2(a_n.longVal, b_n.longVal);
}

static inline int rlt_l1ml2n(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement a_n;

    Bls12381Fr_toNormal(&a_n, a);

    return rltL1L2(a_n.longVal, b->longVal);
}

static inline int rlt_s1l2n(PBls12381FrElement a,PBls12381FrElement b)
{
    Bls12381FrElement a_n;

    Bls12381Fr_toLongNormal(&a_n,a);

    return rltL1L2(a_n.longVal, b->longVal);
}

static inline int rlt_l1ms2(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement a_n;
    Bls12381FrElement b_ln;

    Bls12381Fr_toLongNormal(&b_ln ,b);
    Bls12381Fr_toNormal(&a_n, a);

    return rltL1L2(a_n.longVal, b_ln.longVal);
}

static inline int rlt_s1l2m(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toLongNormal(&a_n, a);
    Bls12381Fr_toNormal(&b_n, b);

    return rltL1L2(a_n.longVal, b_n.longVal);
}

static inline int rlt_l1ns2(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement b_n;

    Bls12381Fr_toLongNormal(&b_n, b);

    return rltL1L2(a->longVal, b_n.longVal);
}

int32_t Bls12381Fr_rlt(PBls12381FrElement a, PBls12381FrElement b)
{
    int32_t result;

    if (a->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_LONG)
        {
            if (a->type & Bls12381Fr_MONTGOMERY)
            {
                if (b->type & Bls12381Fr_MONTGOMERY)
                {
                    result = rlt_l1ml2m(a, b);
                }
                else
                {
                    result = rlt_l1ml2n(a, b);
                }
            }
            else if (b->type & Bls12381Fr_MONTGOMERY)
            {
                result = rlt_l1nl2m(a, b);
            }
            else
            {
                result = rlt_l1nl2n(a, b);
            }
        }
        else if (a->type & Bls12381Fr_MONTGOMERY)
        {
            result = rlt_l1ms2(a, b);
        }
        else
        {
            result = rlt_l1ns2(a, b);
        }
    }
    else if (b->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_MONTGOMERY)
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

void Bls12381Fr_lt(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->shortVal = Bls12381Fr_rlt(a, b);
    r->type = Bls12381Fr_SHORT;
}

void Bls12381Fr_geq(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
   int32_t result = Bls12381Fr_rlt(a, b);
   result ^= 0x1;

   r->shortVal = result;
   r->type = Bls12381Fr_SHORT;
}

static inline int Bls12381Fr_rawSNeg(int64_t *r, int32_t a)
{
    *r = -(int64_t)a;

    return has_add32_overflow(*r);
}

void Bls12381Fr_neg(PBls12381FrElement r, PBls12381FrElement a)
{
    if (a->type & Bls12381Fr_LONG)
    {
        r->type = a->type;
        r->shortVal = a->shortVal;
        Bls12381Fr_rawNeg(r->longVal, a->longVal);
    }
    else
    {
        int64_t a_shortVal;

        int overflow = Bls12381Fr_rawSNeg(&a_shortVal, a->shortVal);

        if (overflow)
        {
            Bls12381Fr_rawCopyS2L(r->longVal, a_shortVal);
            r->type = Bls12381Fr_LONG;
            r->shortVal = 0;
        }
        else
        {
            r->type = Bls12381Fr_SHORT;
            r->shortVal = (int32_t)a_shortVal;
        }
    }
}

static inline int reqL1L2(Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    return Bls12381Fr_rawCmp(pRawB, pRawA) == 0;
}

static inline int req_s1s2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    return (a->shortVal == b->shortVal) ? 1 : 0;
}

static inline int req_l1nl2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    return reqL1L2(a->longVal, b->longVal);
}

static inline int req_l1nl2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement a_m;
    Bls12381Fr_toMontgomery(&a_m, a);

    return reqL1L2(a_m.longVal, b->longVal);
}

static inline int req_l1ml2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    return reqL1L2(a->longVal, b->longVal);
}

static inline int req_l1ml2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement b_m;
    Bls12381Fr_toMontgomery(&b_m, b);

    return reqL1L2(a->longVal, b_m.longVal);
}

static inline int req_s1l2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement a_n;
    Bls12381Fr_toLongNormal(&a_n, a);

    return reqL1L2(a_n.longVal, b->longVal);
}

static inline int req_l1ms2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement b_m;
    Bls12381Fr_toMontgomery(&b_m, b);

    return reqL1L2(a->longVal, b_m.longVal);
}

static inline int req_s1l2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement a_m;
    Bls12381Fr_toMontgomery(&a_m, a);

    return reqL1L2(a_m.longVal, b->longVal);
}

static inline int req_l1ns2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement b_n;
    Bls12381Fr_toLongNormal(&b_n, b);

    return reqL1L2(a->longVal, b_n.longVal);
}

// Compares two elements of any kind
int Bls12381Fr_req(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    int result;

    if (a->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_LONG)
        {
            if (a->type & Bls12381Fr_MONTGOMERY)
            {
                if (b->type & Bls12381Fr_MONTGOMERY)
                {
                    result = req_l1ml2m(r, a, b);
                }
                else
                {
                    result = req_l1ml2n(r, a, b);
                }
            }
            else if (b->type & Bls12381Fr_MONTGOMERY)
            {
                result = req_l1nl2m(r, a, b);
            }
            else
            {
                result = req_l1nl2n(r, a, b);
            }
        }
        else if (a->type & Bls12381Fr_MONTGOMERY)
        {
            result = req_l1ms2(r, a, b);
        }
        else
        {
            result = req_l1ns2(r, a, b);
        }
    }
    else if (b->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_MONTGOMERY)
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

void Bls12381Fr_eq(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->shortVal = Bls12381Fr_req(r, a, b);
    r->type = Bls12381Fr_SHORT;
}

void Bls12381Fr_neq(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    int result = Bls12381Fr_req(r, a, b);

    r->shortVal = result ^ 0x1;
    r->type = Bls12381Fr_SHORT;
}

// Logical or between two elements
void Bls12381Fr_lor(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    int32_t is_true_a;

    if (a->type & Bls12381Fr_LONG)
    {
        is_true_a = !Bls12381Fr_rawIsZero(a->longVal);
    }
    else
    {
        is_true_a = a->shortVal ? 1 : 0;
    }

    int32_t is_true_b;

    if (b->type & Bls12381Fr_LONG)
    {
        is_true_b = !Bls12381Fr_rawIsZero(b->longVal);
    }
    else
    {
        is_true_b = b->shortVal ? 1 : 0;
    }

    r->shortVal = is_true_a | is_true_b;
    r->type = Bls12381Fr_SHORT;
}

void Bls12381Fr_lnot(PBls12381FrElement r, PBls12381FrElement a)
{
    if (a->type & Bls12381Fr_LONG)
    {
        r->shortVal = Bls12381Fr_rawIsZero(a->longVal);
    }
    else
    {
        r->shortVal = a->shortVal ? 0 : 1;
    }

    r->type = Bls12381Fr_SHORT;
}


static inline int rgt_s1s2(PBls12381FrElement a, PBls12381FrElement b)
{
    return (a->shortVal > b->shortVal) ? 1 : 0;
}

static inline int rgtRawL1L2(Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    int result = Bls12381Fr_rawCmp(pRawB, pRawA);

    return (result < 0) ? 1 : 0;
}

static inline int rgtl1l2_n1(Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    int result = Bls12381Fr_rawCmp(half, pRawB);

    if (result < 0)
    {
        return rgtRawL1L2(pRawA, pRawB);
    }
    return 0;
}

static inline int rgtl1l2_p1(Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    int result = Bls12381Fr_rawCmp(half, pRawB);

    if (result < 0)
    {
        return 1;
    }
    return rgtRawL1L2(pRawA, pRawB);
}

static inline int rgtL1L2(Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    int result = Bls12381Fr_rawCmp(half, pRawA);

    if (result < 0)
    {
        return rgtl1l2_n1(pRawA, pRawB);
    }

    return rgtl1l2_p1(pRawA, pRawB);
}

static inline int rgt_l1nl2n(PBls12381FrElement a, PBls12381FrElement b)
{
    return rgtL1L2(a->longVal, b->longVal);
}

static inline int rgt_l1nl2m(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement b_n;
    Bls12381Fr_toNormal(&b_n, b);

    return rgtL1L2(a->longVal, b_n.longVal);
}

static inline int rgt_l1ml2m(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&a_n, a);
    Bls12381Fr_toNormal(&b_n, b);

    return rgtL1L2(a_n.longVal, b_n.longVal);
}

static inline int rgt_l1ml2n(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement a_n;
    Bls12381Fr_toNormal(&a_n, a);

    return rgtL1L2(a_n.longVal, b->longVal);
}

static inline int rgt_s1l2n(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement a_n;
    Bls12381Fr_toLongNormal(&a_n, a);

    return rgtL1L2(a_n.longVal, b->longVal);
}

static inline int rgt_l1ms2(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&a_n, a);
    Bls12381Fr_toLongNormal(&b_n, b);

    return rgtL1L2(a_n.longVal, b_n.longVal);
}

static inline int rgt_s1l2m(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toLongNormal(&a_n, a);
    Bls12381Fr_toNormal(&b_n, b);

    return rgtL1L2(a_n.longVal, b_n.longVal);
}

static inline int rgt_l1ns2(PBls12381FrElement a, PBls12381FrElement b)
{
    Bls12381FrElement b_n;
    Bls12381Fr_toLongNormal(&b_n, b);

    return rgtL1L2(a->longVal, b_n.longVal);
}

int Bls12381Fr_rgt(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    int result = 0;

    if (a->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_LONG)
        {
            if (a->type & Bls12381Fr_MONTGOMERY)
            {
                if (b->type & Bls12381Fr_MONTGOMERY)
                {
                    result = rgt_l1ml2m(a, b);
                }
                else
                {
                    result = rgt_l1ml2n(a, b);
                }
            }
            else if (b->type & Bls12381Fr_MONTGOMERY)
            {
                result = rgt_l1nl2m(a, b);
            }
            else
            {
                result = rgt_l1nl2n(a, b);
            }
        }
        else if (a->type & Bls12381Fr_MONTGOMERY)
        {
            result = rgt_l1ms2(a, b);
        }
        else
        {
            result = rgt_l1ns2(a, b);
        }
    }
    else if (b->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_MONTGOMERY)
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

void Bls12381Fr_gt(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->shortVal = Bls12381Fr_rgt(r, a, b);
    r->type = Bls12381Fr_SHORT;
}

void Bls12381Fr_leq(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
   int32_t result = Bls12381Fr_rgt(r, a, b);
   result ^= 0x1;

   r->shortVal = result;
   r->type = Bls12381Fr_SHORT;
}

// Logical and between two elements
void Bls12381Fr_land(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    int32_t is_true_a;

    if (a->type & Bls12381Fr_LONG)
    {
        is_true_a = !Bls12381Fr_rawIsZero(a->longVal);
    }
    else
    {
        is_true_a = a->shortVal ? 1 : 0;
    }

    int32_t is_true_b;

    if (b->type & Bls12381Fr_LONG)
    {
        is_true_b = !Bls12381Fr_rawIsZero(b->longVal);
    }
    else
    {
        is_true_b = b->shortVal ? 1 : 0;
    }

    r->shortVal = is_true_a & is_true_b;
    r->type = Bls12381Fr_SHORT;
}

static inline void and_s1s2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    if (a->shortVal >= 0 && b->shortVal >= 0)
    {
        int32_t result = a->shortVal & b->shortVal;
        r->shortVal = result;
        r->type = Bls12381Fr_SHORT;
        return;
    }

    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toLongNormal(&a_n, a);
    Bls12381Fr_toLongNormal(&b_n, b);

    Bls12381Fr_rawAnd(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void and_l1nl2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;
    Bls12381Fr_rawAnd(r->longVal, a->longVal, b->longVal);
}

static inline void and_l1nl2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement b_n;
    Bls12381Fr_toNormal(&b_n, b);

    Bls12381Fr_rawAnd(r->longVal, a->longVal, b_n.longVal);
}

static inline void and_l1ml2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&a_n, a);
    Bls12381Fr_toNormal(&b_n, b);

    Bls12381Fr_rawAnd(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void and_l1ml2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381Fr_toNormal(&a_n, a);

    Bls12381Fr_rawAnd(r->longVal, a_n.longVal, b->longVal);
}

static inline void and_s1l2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;

    if (a->shortVal >= 0)
    {
        a_n = {0, 0, {(uint64_t)a->shortVal}};
    }
    else
    {
        Bls12381Fr_toLongNormal(&a_n, a);
    }

    Bls12381Fr_rawAnd(r->longVal, a_n.longVal, b->longVal);
}

static inline void and_l1ms2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&a_n, a);

    if (b->shortVal >= 0)
    {
        b_n = {0, 0, {(uint64_t)b->shortVal}};
    }
    else
    {
        Bls12381Fr_toLongNormal(&b_n, b);
    }

    Bls12381Fr_rawAnd(r->longVal, b_n.longVal, a_n.longVal);
}

static inline void and_s1l2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&b_n, b);

    if (a->shortVal >= 0)
    {
        a_n = {0, 0, {(uint64_t)a->shortVal}};
    }
    else
    {
        Bls12381Fr_toLongNormal(&a_n, a);
    }

    Bls12381Fr_rawAnd(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void and_l1ns2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement b_n;

    if (b->shortVal >= 0)
    {
        b_n = {0, 0, {(uint64_t)b->shortVal}};
    }
    else
    {
        Bls12381Fr_toLongNormal(&b_n, b);
    }

    Bls12381Fr_rawAnd(r->longVal, a->longVal, b_n.longVal);
}

// Ands two elements of any kind
void Bls12381Fr_band(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    if (a->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_LONG)
        {
            if (a->type & Bls12381Fr_MONTGOMERY)
            {
                if (b->type & Bls12381Fr_MONTGOMERY)
                {
                    and_l1ml2m(r, a, b);
                }
                else
                {
                    and_l1ml2n(r, a, b);
                }
            }
            else if (b->type & Bls12381Fr_MONTGOMERY)
            {
                and_l1nl2m(r, a, b);
            }
            else
            {
                and_l1nl2n(r, a, b);
            }
        }
        else if (a->type & Bls12381Fr_MONTGOMERY)
        {
            and_l1ms2(r, a, b);
        }
        else
        {
           and_l1ns2(r, a, b);
        }
    }
    else if (b->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_MONTGOMERY)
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

void Bls12381Fr_rawZero(Bls12381FrRawElement pRawResult)
{
    std::memset(pRawResult, 0, sizeof(Bls12381FrRawElement));
}

static inline void rawShl(Bls12381FrRawElement r, Bls12381FrRawElement a, uint64_t b)
{
    if (b == 0)
    {
        Bls12381Fr_rawCopy(r, a);
        return;
    }

    if (b >= 255)
    {
        Bls12381Fr_rawZero(r);
        return;
    }

    Bls12381Fr_rawShl(r, a, b);
}

static inline void rawShr(Bls12381FrRawElement r, Bls12381FrRawElement a, uint64_t b)
{
    if (b == 0)
    {
        Bls12381Fr_rawCopy(r, a);
        return;
    }

    if (b >= 255)
    {
        Bls12381Fr_rawZero(r);
        return;
    }

    Bls12381Fr_rawShr(r,a, b);
}

static inline void Bls12381Fr_setzero(PBls12381FrElement r)
{
    r->type = 0;
    r->shortVal = 0;
}

static inline void do_shlcl(PBls12381FrElement r, PBls12381FrElement a, uint64_t b)
{
    Bls12381FrElement a_long;
    Bls12381Fr_toLongNormal(&a_long, a);

    r->type = Bls12381Fr_LONG;
    rawShl(r->longVal, a_long.longVal, b);
}

static inline void do_shlln(PBls12381FrElement r, PBls12381FrElement a, uint64_t b)
{
    r->type = Bls12381Fr_LONG;
    rawShl(r->longVal, a->longVal, b);
}

static inline void do_shl(PBls12381FrElement r, PBls12381FrElement a, uint64_t b)
{
    if (a->type & Bls12381Fr_LONG)
    {
        if (a->type == Bls12381Fr_LONGMONTGOMERY)
        {
            Bls12381FrElement a_long;
            Bls12381Fr_toNormal(&a_long, a);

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
            Bls12381Fr_setzero(r);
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
                r->type = Bls12381Fr_SHORT;
                r->shortVal = a_shortVal;
            }
        }
    }
}

static inline void do_shrln(PBls12381FrElement r, PBls12381FrElement a, uint64_t b)
{
    r->type = Bls12381Fr_LONG;
    rawShr(r->longVal, a->longVal, b);
}

static inline void do_shrl(PBls12381FrElement r, PBls12381FrElement a, uint64_t b)
{
    if (a->type == Bls12381Fr_LONGMONTGOMERY)
    {
        Bls12381FrElement a_long;
        Bls12381Fr_toNormal(&a_long, a);

        do_shrln(r, &a_long, b);
    }
    else
    {
        do_shrln(r, a, b);
    }
}

static inline void do_shr(PBls12381FrElement r, PBls12381FrElement a, uint64_t b)
{
    if (a->type & Bls12381Fr_LONG)
    {
        do_shrl(r, a, b);
    }
    else
    {
        int64_t a_shortVal = a->shortVal;

        if (a_shortVal == 0)
        {
            Bls12381Fr_setzero(r);
        }
        else if (a_shortVal < 0)
        {
            Bls12381FrElement a_long;
            Bls12381Fr_toLongNormal(&a_long, a);

            do_shrl(r, &a_long, b);
        }
        else if(b >= 31)
        {
            Bls12381Fr_setzero(r);
        }
        else
        {
            a_shortVal >>= b;

            r->shortVal = a_shortVal;
            r->type = Bls12381Fr_SHORT;
        }
    }
}

static inline void Bls12381Fr_shr_big_shift(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    static Bls12381FrRawElement max_shift = {255};

    Bls12381FrRawElement shift;

    Bls12381Fr_rawSubRegular(shift, Bls12381Fr_q.longVal, b->longVal);

    if (Bls12381Fr_rawCmp(shift, max_shift) >= 0)
    {
        Bls12381Fr_setzero(r);
    }
    else
    {
        do_shl(r, a, shift[0]);
    }
}

static inline void Bls12381Fr_shr_long(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    static Bls12381FrRawElement max_shift = {255};

    if (Bls12381Fr_rawCmp(b->longVal, max_shift) >= 0)
    {
        Bls12381Fr_shr_big_shift(r, a, b);
    }
    else
    {
        do_shr(r, a, b->longVal[0]);
    }
}

void Bls12381Fr_shr(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    if (b->type & Bls12381Fr_LONG)
    {
        if (b->type == Bls12381Fr_LONGMONTGOMERY)
        {
            Bls12381FrElement b_long;
            Bls12381Fr_toNormal(&b_long, b);

            Bls12381Fr_shr_long(r, a, &b_long);
        }
        else
        {
            Bls12381Fr_shr_long(r, a, b);
        }
    }
    else
    {
        int64_t b_shortVal = b->shortVal;

        if (b_shortVal < 0)
        {
            b_shortVal = -b_shortVal;

            if (b_shortVal >= 255)
            {
                Bls12381Fr_setzero(r);
            }
            else
            {
                do_shl(r, a, b_shortVal);
            }
        }
        else if (b_shortVal >= 255)
        {
            Bls12381Fr_setzero(r);
        }
        else
        {
            do_shr(r, a, b_shortVal);
        }
    }
}

static inline void Bls12381Fr_shl_big_shift(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    static Bls12381FrRawElement max_shift = {255};

    Bls12381FrRawElement shift;

    Bls12381Fr_rawSubRegular(shift, Bls12381Fr_q.longVal, b->longVal);

    if (Bls12381Fr_rawCmp(shift, max_shift) >= 0)
    {
        Bls12381Fr_setzero(r);
    }
    else
    {
        do_shr(r, a, shift[0]);
    }
}

static inline void Bls12381Fr_shl_long(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    static Bls12381FrRawElement max_shift = {255};

    if (Bls12381Fr_rawCmp(b->longVal, max_shift) >= 0)
    {
        Bls12381Fr_shl_big_shift(r, a, b);
    }
    else
    {
        do_shl(r, a, b->longVal[0]);
    }
}

void Bls12381Fr_shl(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    if (b->type & Bls12381Fr_LONG)
    {
        if (b->type == Bls12381Fr_LONGMONTGOMERY)
        {
            Bls12381FrElement b_long;
            Bls12381Fr_toNormal(&b_long, b);

            Bls12381Fr_shl_long(r, a, &b_long);
        }
        else
        {
            Bls12381Fr_shl_long(r, a, b);
        }
    }
    else
    {
        int64_t b_shortVal = b->shortVal;

        if (b_shortVal < 0)
        {
            b_shortVal = -b_shortVal;

            if (b_shortVal >= 255)
            {
                Bls12381Fr_setzero(r);
            }
            else
            {
                do_shr(r, a, b_shortVal);
            }
        }
        else if (b_shortVal >= 255)
        {
            Bls12381Fr_setzero(r);
        }
        else
        {
            do_shl(r, a, b_shortVal);
        }
    }
}

void Bls12381Fr_square(PBls12381FrElement r, PBls12381FrElement a)
{
    if (a->type & Bls12381Fr_LONG)
    {
        if (a->type == Bls12381Fr_LONGMONTGOMERY)
        {
            r->type = Bls12381Fr_LONGMONTGOMERY;
            Bls12381Fr_rawMSquare(r->longVal, a->longVal);
        }
        else
        {
            r->type = Bls12381Fr_LONGMONTGOMERY;
            Bls12381Fr_rawMSquare(r->longVal, a->longVal);
            Bls12381Fr_rawMMul(r->longVal, r->longVal, Bls12381Fr_R3.longVal);
        }
    }
    else
    {
        int64_t result;

        int overflow = Bls12381Fr_rawSMul(&result, a->shortVal, a->shortVal);

        if (overflow)
        {
            Bls12381Fr_rawCopyS2L(r->longVal, result);
            r->type = Bls12381Fr_LONG;
            r->shortVal = 0;
        }
        else
        {
            // done the same way as in intel asm implementation
            r->shortVal = (int32_t)result;
            r->type = Bls12381Fr_SHORT;
            //

            Bls12381Fr_rawCopyS2L(r->longVal, result);
            r->type = Bls12381Fr_LONG;
            r->shortVal = 0;
        }
    }
}

static inline void or_s1s2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    if (a->shortVal >= 0 && b->shortVal >= 0)
    {
        r->shortVal = a->shortVal | b->shortVal;
        r->type = Bls12381Fr_SHORT;
        return;
    }

    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toLongNormal(&a_n, a);
    Bls12381Fr_toLongNormal(&b_n, b);

    Bls12381Fr_rawOr(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void or_s1l2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&b_n, b);

    if (a->shortVal >= 0)
    {
        a_n = {0, 0, {(uint64_t)a->shortVal}};
    }
    else
    {
        Bls12381Fr_toLongNormal(&a_n, a);
    }

    Bls12381Fr_rawOr(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void or_s1l2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;

    if (a->shortVal >= 0)
    {
        a_n = {0, 0, {(uint64_t)a->shortVal}};
    }
    else
    {
        Bls12381Fr_toLongNormal(&a_n, a);
    }

    Bls12381Fr_rawOr(r->longVal, a_n.longVal, b->longVal);
}

static inline void or_l1ns2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement b_n;

    if (b->shortVal >= 0)
    {
        b_n = {0, 0, {(uint64_t)b->shortVal}};
    }
    else
    {
        Bls12381Fr_toLongNormal(&b_n, b);
    }

    Bls12381Fr_rawOr(r->longVal, a->longVal, b_n.longVal);
}

static inline void or_l1ms2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&a_n, a);

    if (b->shortVal >= 0)
    {
        b_n = {0, 0, {(uint64_t)b->shortVal}};
    }
    else
    {
        Bls12381Fr_toLongNormal(&b_n, b);
    }

    Bls12381Fr_rawOr(r->longVal, b_n.longVal, a_n.longVal);
}

static inline void or_l1nl2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;
    Bls12381Fr_rawOr(r->longVal, a->longVal, b->longVal);
}

static inline void or_l1nl2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement b_n;
    Bls12381Fr_toNormal(&b_n, b);

    Bls12381Fr_rawOr(r->longVal, a->longVal, b_n.longVal);
}

static inline void or_l1ml2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381Fr_toNormal(&a_n, a);

    Bls12381Fr_rawOr(r->longVal, a_n.longVal, b->longVal);
}

static inline void or_l1ml2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&a_n, a);
    Bls12381Fr_toNormal(&b_n, b);

    Bls12381Fr_rawOr(r->longVal, a_n.longVal, b_n.longVal);
}


void Bls12381Fr_bor(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    if (a->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_LONG)
        {
            if (a->type & Bls12381Fr_MONTGOMERY)
            {
                if (b->type & Bls12381Fr_MONTGOMERY)
                {
                    or_l1ml2m(r, a, b);
                }
                else
                {
                    or_l1ml2n(r, a, b);
                }
            }
            else if (b->type & Bls12381Fr_MONTGOMERY)
            {
                or_l1nl2m(r, a, b);
            }
            else
            {
                or_l1nl2n(r, a, b);
            }
        }
        else if (a->type & Bls12381Fr_MONTGOMERY)
        {
            or_l1ms2(r, a, b);
        }
        else
        {
           or_l1ns2(r, a, b);
        }
    }
    else if (b->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_MONTGOMERY)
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

static inline void xor_s1s2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    if (a->shortVal >= 0 && b->shortVal >= 0)
    {
        r->shortVal = a->shortVal ^ b->shortVal;
        r->type = Bls12381Fr_SHORT;
        return;
    }

    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toLongNormal(&a_n, a);
    Bls12381Fr_toLongNormal(&b_n, b);

    Bls12381Fr_rawXor(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void xor_s1l2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;

    if (a->shortVal >= 0)
    {
        a_n = {0, 0, {(uint64_t)a->shortVal}};
    }
    else
    {
        Bls12381Fr_toLongNormal(&a_n, a);
    }

    Bls12381Fr_rawXor(r->longVal, a_n.longVal, b->longVal);
}

static inline void xor_s1l2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&b_n, b);

    if (a->shortVal >= 0)
    {
        a_n = {0, 0, {(uint64_t)a->shortVal}};
    }
    else
    {
        Bls12381Fr_toLongNormal(&a_n, a);
    }

    Bls12381Fr_rawXor(r->longVal, a_n.longVal, b_n.longVal);
}

static inline void xor_l1ns2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement b_n;

    if (b->shortVal >= 0)
    {
        b_n = {0, 0, {(uint64_t)b->shortVal}};
    }
    else
    {
        Bls12381Fr_toLongNormal(&b_n, b);
    }

    Bls12381Fr_rawXor(r->longVal, a->longVal, b_n.longVal);
}

static inline void xor_l1ms2(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&a_n, a);

    if (b->shortVal >= 0)
    {
        b_n = {0, 0, {(uint64_t)b->shortVal}};
    }
    else
    {
        Bls12381Fr_toLongNormal(&b_n, b);
    }

    Bls12381Fr_rawXor(r->longVal, b_n.longVal, a_n.longVal);
}

static inline void xor_l1nl2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;
    Bls12381Fr_rawXor(r->longVal, a->longVal, b->longVal);
}

static inline void xor_l1nl2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement b_n;
    Bls12381Fr_toNormal(&b_n, b);

    Bls12381Fr_rawXor(r->longVal, a->longVal, b_n.longVal);
}

static inline void xor_l1ml2n(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381Fr_toNormal(&a_n, a);

    Bls12381Fr_rawXor(r->longVal, a_n.longVal, b->longVal);
}

static inline void xor_l1ml2m(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    r->type = Bls12381Fr_LONG;

    Bls12381FrElement a_n;
    Bls12381FrElement b_n;

    Bls12381Fr_toNormal(&a_n, a);
    Bls12381Fr_toNormal(&b_n, b);

    Bls12381Fr_rawXor(r->longVal, a_n.longVal, b_n.longVal);
}

void Bls12381Fr_bxor(PBls12381FrElement r, PBls12381FrElement a, PBls12381FrElement b)
{
    if (a->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_LONG)
        {
            if (a->type & Bls12381Fr_MONTGOMERY)
            {
                if (b->type & Bls12381Fr_MONTGOMERY)
                {
                    xor_l1ml2m(r, a, b);
                }
                else
                {
                    xor_l1ml2n(r, a, b);
                }
            }
            else if (b->type & Bls12381Fr_MONTGOMERY)
            {
                xor_l1nl2m(r, a, b);
            }
            else
            {
                xor_l1nl2n(r, a, b);
            }
        }
        else if (a->type & Bls12381Fr_MONTGOMERY)
        {
            xor_l1ms2(r, a, b);
        }
        else
        {
           xor_l1ns2(r, a, b);
        }
    }
    else if (b->type & Bls12381Fr_LONG)
    {
        if (b->type & Bls12381Fr_MONTGOMERY)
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

void Bls12381Fr_bnot(PBls12381FrElement r, PBls12381FrElement a)
{
    r->type = Bls12381Fr_LONG;

    if (a->type == Bls12381Fr_LONG)
    {
        if (a->type & Bls12381Fr_MONTGOMERY)
        {
            Bls12381FrElement a_n;
            Bls12381Fr_toNormal(&a_n, a);

            Bls12381Fr_rawNot(r->longVal, a_n.longVal);
        }
        else
        {
            Bls12381Fr_rawNot(r->longVal, a->longVal);
        }
    }
    else
    {
        Bls12381FrElement a_n;
        Bls12381Fr_toLongNormal(&a_n, a);

        Bls12381Fr_rawNot(r->longVal, a_n.longVal);
    }
}
