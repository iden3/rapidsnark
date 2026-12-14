#include "bls12381fr_element.hpp"
#include <gmp.h>
#include <cstring>

// uint64_t and mp_limb_t are distinct types on some platforms (e.g. macOS)
static_assert(sizeof(mp_limb_t) == sizeof(uint64_t), "64-bit GMP limbs required");
static inline mp_ptr    L(uint64_t *p)       { return reinterpret_cast<mp_ptr>(p); }
static inline mp_srcptr L(const uint64_t *p) { return reinterpret_cast<mp_srcptr>(p); }

static uint64_t     Bls12381Fr_rawq[] = {0xffffffff00000001,0x53bda402fffe5bfe,0x3339d80809a1d805,0x73eda753299d7d48, 0};
static Bls12381FrRawElement Bls12381Fr_rawR2  = {0xc999e990f3f29c6d,0x2b6cedcb87925c23,0x05d314967254398f,0x0748d9d99f59ff11};
static uint64_t     Bls12381Fr_np     = 0xfffffffeffffffff;
static uint64_t     lboMask   = 0x7fffffffffffffff;
static Bls12381FrRawElement zero      = {0};


void Bls12381Fr_rawAdd(Bls12381FrRawElement pRawResult, const Bls12381FrRawElement pRawA, const Bls12381FrRawElement pRawB)
{
    uint64_t carry = mpn_add_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fr_N64);

    if(carry || mpn_cmp(L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawAddLS(Bls12381FrRawElement pRawResult, Bls12381FrRawElement pRawA, uint64_t rawB)
{
    uint64_t carry = mpn_add_1(L(pRawResult), L(pRawA), Bls12381Fr_N64, rawB);

    if(carry || mpn_cmp(L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawSub(Bls12381FrRawElement pRawResult, const Bls12381FrRawElement pRawA, const Bls12381FrRawElement pRawB)
{
    uint64_t carry = mpn_sub_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fr_N64);

    if(carry)
    {
        mpn_add_n(L(pRawResult), L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawSubRegular(Bls12381FrRawElement pRawResult, Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    mpn_sub_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fr_N64);
}

void Bls12381Fr_rawSubSL(Bls12381FrRawElement pRawResult, uint64_t rawA, Bls12381FrRawElement pRawB)
{
    Bls12381FrRawElement pRawA = {rawA};

    uint64_t carry = mpn_sub_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fr_N64);

    if(carry)
    {
        mpn_add_n(L(pRawResult), L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawSubLS(Bls12381FrRawElement pRawResult, Bls12381FrRawElement pRawA, uint64_t rawB)
{
    uint64_t carry = mpn_sub_1(L(pRawResult), L(pRawA), Bls12381Fr_N64, rawB);

    if(carry)
    {
        mpn_add_n(L(pRawResult), L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawNeg(Bls12381FrRawElement pRawResult, const Bls12381FrRawElement pRawA)
{
    if (mpn_cmp(L(pRawA), L(zero), Bls12381Fr_N64) != 0)
    {
        mpn_sub_n(L(pRawResult), L(Bls12381Fr_rawq), L(pRawA), Bls12381Fr_N64);
    }
    else
    {
        mpn_copyi(L(pRawResult), L(zero), Bls12381Fr_N64);
    }
}

//  Substracts a long element and a short element form 0
void Bls12381Fr_rawNegLS(Bls12381FrRawElement pRawResult, Bls12381FrRawElement pRawA, uint64_t rawB)
{
    uint64_t carry1 = mpn_sub_1(L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64, rawB);
    uint64_t carry2 = mpn_sub_n(L(pRawResult), L(pRawResult), L(pRawA), Bls12381Fr_N64);

    if (carry1 || carry2)
    {
        mpn_add_n(L(pRawResult), L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawCopy(Bls12381FrRawElement pRawResult, const Bls12381FrRawElement pRawA)
{
    memcpy(pRawResult, pRawA, sizeof(Bls12381FrRawElement));
}

int Bls12381Fr_rawIsEq(const Bls12381FrRawElement pRawA, const Bls12381FrRawElement pRawB)
{
    return mpn_cmp(L(pRawA), L(pRawB), Bls12381Fr_N64) == 0;
}

void Bls12381Fr_rawMMul(Bls12381FrRawElement pRawResult, const Bls12381FrRawElement pRawA, const Bls12381FrRawElement pRawB)
{
    const mp_size_t  N = Bls12381Fr_N64+1;
    const uint64_t  *mq = Bls12381Fr_rawq;
    uint64_t  np0;
    uint64_t  product0[N] = {0};
    uint64_t  product1[N] = {0};
    uint64_t  product2[N] = {0};
    uint64_t  product3[N] = {0};

    product0[N-1] = mpn_mul_1(L(product0), L(pRawB), Bls12381Fr_N64, pRawA[0]);

    np0 = Bls12381Fr_np * product0[0];
    product1[1] = mpn_addmul_1(L(product0), L(mq), N, np0);

    product1[N-1] = mpn_addmul_1(L(product1), L(pRawB), Bls12381Fr_N64, pRawA[1]);
    mpn_add(L(product1), L(product1), N, L(product0+1), N-1);

    np0 = Bls12381Fr_np * product1[0];
    product2[1] = mpn_addmul_1(L(product1), L(mq), N, np0);

    product2[N-1] = mpn_addmul_1(L(product2), L(pRawB), Bls12381Fr_N64, pRawA[2]);
    mpn_add(L(product2), L(product2), N, L(product1+1), N-1);

    np0 = Bls12381Fr_np * product2[0];
    product3[1] = mpn_addmul_1(L(product2), L(mq), N, np0);

    product3[N-1] = mpn_addmul_1(L(product3), L(pRawB), Bls12381Fr_N64, pRawA[3]);
    mpn_add(L(product3), L(product3), N, L(product2+1), N-1);

    np0 = Bls12381Fr_np * product3[0];
    mpn_addmul_1(L(product3), L(mq), N, np0);

    mpn_copyi(L(pRawResult), L(product3+1), Bls12381Fr_N64);

    if (mpn_cmp(L(pRawResult), L(mq), Bls12381Fr_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(mq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawMSquare(Bls12381FrRawElement pRawResult, const Bls12381FrRawElement pRawA)
{
    Bls12381Fr_rawMMul(pRawResult, pRawA, pRawA);
}

void Bls12381Fr_rawMMul1(Bls12381FrRawElement pRawResult, const Bls12381FrRawElement pRawA, uint64_t pRawB)
{
    const mp_size_t  N = Bls12381Fr_N64+1;
    const uint64_t  *mq = Bls12381Fr_rawq;
    uint64_t  np0;
    uint64_t  product0[N] = {0};
    uint64_t  product1[N] = {0};
    uint64_t  product2[N] = {0};
    uint64_t  product3[N] = {0};

    product0[N-1] = mpn_mul_1(L(product0), L(pRawA), Bls12381Fr_N64, pRawB);

    np0 = Bls12381Fr_np * product0[0];
    product1[1] = mpn_addmul_1(L(product0), L(mq), N, np0);
    mpn_add(L(product1), L(product1), N, L(product0+1), N-1);

    np0 = Bls12381Fr_np * product1[0];
    product2[1] = mpn_addmul_1(L(product1), L(mq), N, np0);
    mpn_add(L(product2), L(product2), N, L(product1+1), N-1);

    np0 = Bls12381Fr_np * product2[0];
    product3[1] = mpn_addmul_1(L(product2), L(mq), N, np0);
    mpn_add(L(product3), L(product3), N, L(product2+1), N-1);

    np0 = Bls12381Fr_np * product3[0];
    mpn_addmul_1(L(product3), L(mq), N, np0);

    mpn_copyi(L(pRawResult), L(product3+1), Bls12381Fr_N64);

    if (mpn_cmp(L(pRawResult), L(mq), Bls12381Fr_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(mq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawToMontgomery(Bls12381FrRawElement pRawResult, const Bls12381FrRawElement pRawA)
{
    Bls12381Fr_rawMMul(pRawResult, pRawA, Bls12381Fr_rawR2);
}

void Bls12381Fr_rawFromMontgomery(Bls12381FrRawElement pRawResult, const Bls12381FrRawElement pRawA)
{
    const mp_size_t  N = Bls12381Fr_N64+1;
    const uint64_t  *mq = Bls12381Fr_rawq;
    uint64_t  np0;
    uint64_t  product0[N];
    uint64_t  product1[N] = {0};
    uint64_t  product2[N] = {0};
    uint64_t  product3[N] = {0};

    mpn_copyi(L(product0), L(pRawA), Bls12381Fr_N64); product0[N-1] = 0;

    np0 = Bls12381Fr_np * product0[0];
    product1[1] = mpn_addmul_1(L(product0), L(mq), N, np0);
    mpn_add(L(product1), L(product1), N, L(product0+1), N-1);

    np0 = Bls12381Fr_np * product1[0];
    product2[1] = mpn_addmul_1(L(product1), L(mq), N, np0);
    mpn_add(L(product2), L(product2), N, L(product1+1), N-1);

    np0 = Bls12381Fr_np * product2[0];
    product3[1] = mpn_addmul_1(L(product2), L(mq), N, np0);
    mpn_add(L(product3), L(product3), N, L(product2+1), N-1);

    np0 = Bls12381Fr_np * product3[0];
    mpn_addmul_1(L(product3), L(mq), N, np0);

    mpn_copyi(L(pRawResult), L(product3+1), Bls12381Fr_N64);

    if (mpn_cmp(L(pRawResult), L(mq), Bls12381Fr_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(mq), Bls12381Fr_N64);
    }
}

int Bls12381Fr_rawIsZero(const Bls12381FrRawElement rawA)
{
    return mpn_zero_p(L(rawA), Bls12381Fr_N64) ? 1 : 0;
}

int Bls12381Fr_rawCmp(Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    return mpn_cmp(L(pRawA), L(pRawB), Bls12381Fr_N64);
}

void Bls12381Fr_rawSwap(Bls12381FrRawElement pRawResult, Bls12381FrRawElement pRawA)
{
    Bls12381FrRawElement temp;

    Bls12381Fr_rawCopy(temp, pRawResult);
    Bls12381Fr_rawCopy(pRawResult, pRawA);
    Bls12381Fr_rawCopy(pRawA, temp);
}

void Bls12381Fr_rawCopyS2L(Bls12381FrRawElement pRawResult, int64_t val)
{
    pRawResult[0] = val;

    pRawResult[1] = 0;
    pRawResult[2] = 0;
    pRawResult[3] = 0;

    if (val < 0) {

        pRawResult[1] = -1;
        pRawResult[2] = -1;
        pRawResult[3] = -1;

        mpn_add_n(L(pRawResult), L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawAnd(Bls12381FrRawElement pRawResult, Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    mpn_and_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fr_N64);

    pRawResult[3] &= lboMask;

    if (mpn_cmp(L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawOr(Bls12381FrRawElement pRawResult, Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    mpn_ior_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fr_N64);

    pRawResult[3] &= lboMask;

    if (mpn_cmp(L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawXor(Bls12381FrRawElement pRawResult, Bls12381FrRawElement pRawA, Bls12381FrRawElement pRawB)
{
    mpn_xor_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fr_N64);

    pRawResult[3] &= lboMask;

    if (mpn_cmp(L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawShl(Bls12381FrRawElement r, Bls12381FrRawElement a, uint64_t b)
{
    uint64_t bit_shift  = b % 64;
    uint64_t word_shift = b / 64;
    uint64_t word_count = Bls12381Fr_N64 - word_shift;

    mpn_copyi(L(r + word_shift), L(a), word_count);
    std::memset(r, 0, word_shift * sizeof(uint64_t));

    if (bit_shift)
    {
        mpn_lshift(L(r), L(r), Bls12381Fr_N64, bit_shift);
    }

    r[3] &= lboMask;

    if (mpn_cmp(L(r), L(Bls12381Fr_rawq), Bls12381Fr_N64) >= 0)
    {
        mpn_sub_n(L(r), L(r), L(Bls12381Fr_rawq), Bls12381Fr_N64);
    }
}

void Bls12381Fr_rawShr(Bls12381FrRawElement r, Bls12381FrRawElement a, uint64_t b)
{
    const uint64_t bit_shift  = b % 64;
    const uint64_t word_shift = b / 64;
    const uint64_t word_count = Bls12381Fr_N64 - word_shift;

    mpn_copyi(L(r), L(a + word_shift), word_count);
    std::memset(r + word_count, 0, word_shift * sizeof(uint64_t));

    if (bit_shift)
    {
        mpn_rshift(L(r), L(r), Bls12381Fr_N64, bit_shift);
    }
}

void Bls12381Fr_rawNot(Bls12381FrRawElement pRawResult, Bls12381FrRawElement pRawA)
{
    mpn_com(L(pRawResult), L(pRawA), Bls12381Fr_N64);

    pRawResult[3] &= lboMask;

    if (mpn_cmp(L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(Bls12381Fr_rawq), Bls12381Fr_N64);
    }
}
