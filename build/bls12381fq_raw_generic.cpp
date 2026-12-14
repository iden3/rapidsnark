#include "bls12381fq_element.hpp"
#include <gmp.h>
#include <cstring>

// uint64_t and mp_limb_t are distinct types on some platforms (e.g. macOS)
static_assert(sizeof(mp_limb_t) == sizeof(uint64_t), "64-bit GMP limbs required");
static inline mp_ptr    L(uint64_t *p)       { return reinterpret_cast<mp_ptr>(p); }
static inline mp_srcptr L(const uint64_t *p) { return reinterpret_cast<mp_srcptr>(p); }

static uint64_t     Bls12381Fq_rawq[] = {0xb9feffffffffaaab,0x1eabfffeb153ffff,0x6730d2a0f6b0f624,0x64774b84f38512bf,0x4b1ba7b6434bacd7,0x1a0111ea397fe69a, 0};
static Bls12381FqRawElement Bls12381Fq_rawR2  = {0xf4df1f341c341746,0x0a76e6a609d104f1,0x8de5476c4c95b6d5,0x67eb88a9939d83c0,0x9a793e85b519952d,0x11988fe592cae3aa};
static uint64_t     Bls12381Fq_np     = 0x89f3fffcfffcfffd;
static uint64_t     lboMask   = 0x1fffffffffffffff;
static Bls12381FqRawElement zero      = {0};


void Bls12381Fq_rawAdd(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB)
{
    uint64_t carry = mpn_add_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fq_N64);

    if(carry || mpn_cmp(L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawAddLS(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, uint64_t rawB)
{
    uint64_t carry = mpn_add_1(L(pRawResult), L(pRawA), Bls12381Fq_N64, rawB);

    if(carry || mpn_cmp(L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawSub(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB)
{
    uint64_t carry = mpn_sub_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fq_N64);

    if(carry)
    {
        mpn_add_n(L(pRawResult), L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawSubRegular(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    mpn_sub_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fq_N64);
}

void Bls12381Fq_rawSubSL(Bls12381FqRawElement pRawResult, uint64_t rawA, Bls12381FqRawElement pRawB)
{
    Bls12381FqRawElement pRawA = {rawA};

    uint64_t carry = mpn_sub_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fq_N64);

    if(carry)
    {
        mpn_add_n(L(pRawResult), L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawSubLS(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, uint64_t rawB)
{
    uint64_t carry = mpn_sub_1(L(pRawResult), L(pRawA), Bls12381Fq_N64, rawB);

    if(carry)
    {
        mpn_add_n(L(pRawResult), L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawNeg(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA)
{
    if (mpn_cmp(L(pRawA), L(zero), Bls12381Fq_N64) != 0)
    {
        mpn_sub_n(L(pRawResult), L(Bls12381Fq_rawq), L(pRawA), Bls12381Fq_N64);
    }
    else
    {
        mpn_copyi(L(pRawResult), L(zero), Bls12381Fq_N64);
    }
}

//  Substracts a long element and a short element form 0
void Bls12381Fq_rawNegLS(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, uint64_t rawB)
{
    uint64_t carry1 = mpn_sub_1(L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64, rawB);
    uint64_t carry2 = mpn_sub_n(L(pRawResult), L(pRawResult), L(pRawA), Bls12381Fq_N64);

    if (carry1 || carry2)
    {
        mpn_add_n(L(pRawResult), L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawCopy(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA)
{
    memcpy(pRawResult, pRawA, sizeof(Bls12381FqRawElement));
}

int Bls12381Fq_rawIsEq(const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB)
{
    return mpn_cmp(L(pRawA), L(pRawB), Bls12381Fq_N64) == 0;
}

void Bls12381Fq_rawMMul(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB)
{
    const mp_size_t  N = Bls12381Fq_N64+1;
    const uint64_t  *mq = Bls12381Fq_rawq;
    uint64_t  np0;
    uint64_t  product0[N] = {0};
    uint64_t  product1[N] = {0};
    uint64_t  product2[N] = {0};
    uint64_t  product3[N] = {0};
    uint64_t  product4[N] = {0};
    uint64_t  product5[N] = {0};

    product0[N-1] = mpn_mul_1(L(product0), L(pRawB), Bls12381Fq_N64, pRawA[0]);

    np0 = Bls12381Fq_np * product0[0];
    product1[1] = mpn_addmul_1(L(product0), L(mq), N, np0);

    product1[N-1] = mpn_addmul_1(L(product1), L(pRawB), Bls12381Fq_N64, pRawA[1]);
    mpn_add(L(product1), L(product1), N, L(product0+1), N-1);

    np0 = Bls12381Fq_np * product1[0];
    product2[1] = mpn_addmul_1(L(product1), L(mq), N, np0);

    product2[N-1] = mpn_addmul_1(L(product2), L(pRawB), Bls12381Fq_N64, pRawA[2]);
    mpn_add(L(product2), L(product2), N, L(product1+1), N-1);

    np0 = Bls12381Fq_np * product2[0];
    product3[1] = mpn_addmul_1(L(product2), L(mq), N, np0);

    product3[N-1] = mpn_addmul_1(L(product3), L(pRawB), Bls12381Fq_N64, pRawA[3]);
    mpn_add(L(product3), L(product3), N, L(product2+1), N-1);

    np0 = Bls12381Fq_np * product3[0];
    product4[1] = mpn_addmul_1(L(product3), L(mq), N, np0);

    product4[N-1] = mpn_addmul_1(L(product4), L(pRawB), Bls12381Fq_N64, pRawA[4]);
    mpn_add(L(product4), L(product4), N, L(product3+1), N-1);

    np0 = Bls12381Fq_np * product4[0];
    product5[1] = mpn_addmul_1(L(product4), L(mq), N, np0);

    product5[N-1] = mpn_addmul_1(L(product5), L(pRawB), Bls12381Fq_N64, pRawA[5]);
    mpn_add(L(product5), L(product5), N, L(product4+1), N-1);

    np0 = Bls12381Fq_np * product5[0];
    mpn_addmul_1(L(product5), L(mq), N, np0);

    mpn_copyi(L(pRawResult), L(product5+1), Bls12381Fq_N64);

    if (mpn_cmp(L(pRawResult), L(mq), Bls12381Fq_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(mq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawMSquare(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA)
{
    Bls12381Fq_rawMMul(pRawResult, pRawA, pRawA);
}

void Bls12381Fq_rawMMul1(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, uint64_t pRawB)
{
    const mp_size_t  N = Bls12381Fq_N64+1;
    const uint64_t  *mq = Bls12381Fq_rawq;
    uint64_t  np0;
    uint64_t  product0[N] = {0};
    uint64_t  product1[N] = {0};
    uint64_t  product2[N] = {0};
    uint64_t  product3[N] = {0};
    uint64_t  product4[N] = {0};
    uint64_t  product5[N] = {0};

    product0[N-1] = mpn_mul_1(L(product0), L(pRawA), Bls12381Fq_N64, pRawB);

    np0 = Bls12381Fq_np * product0[0];
    product1[1] = mpn_addmul_1(L(product0), L(mq), N, np0);
    mpn_add(L(product1), L(product1), N, L(product0+1), N-1);

    np0 = Bls12381Fq_np * product1[0];
    product2[1] = mpn_addmul_1(L(product1), L(mq), N, np0);
    mpn_add(L(product2), L(product2), N, L(product1+1), N-1);

    np0 = Bls12381Fq_np * product2[0];
    product3[1] = mpn_addmul_1(L(product2), L(mq), N, np0);
    mpn_add(L(product3), L(product3), N, L(product2+1), N-1);

    np0 = Bls12381Fq_np * product3[0];
    product4[1] = mpn_addmul_1(L(product3), L(mq), N, np0);
    mpn_add(L(product4), L(product4), N, L(product3+1), N-1);

    np0 = Bls12381Fq_np * product4[0];
    product5[1] = mpn_addmul_1(L(product4), L(mq), N, np0);
    mpn_add(L(product5), L(product5), N, L(product4+1), N-1);

    np0 = Bls12381Fq_np * product5[0];
    mpn_addmul_1(L(product5), L(mq), N, np0);

    mpn_copyi(L(pRawResult), L(product5+1), Bls12381Fq_N64);

    if (mpn_cmp(L(pRawResult), L(mq), Bls12381Fq_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(mq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawToMontgomery(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA)
{
    Bls12381Fq_rawMMul(pRawResult, pRawA, Bls12381Fq_rawR2);
}

void Bls12381Fq_rawFromMontgomery(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA)
{
    const mp_size_t  N = Bls12381Fq_N64+1;
    const uint64_t  *mq = Bls12381Fq_rawq;
    uint64_t  np0;
    uint64_t  product0[N];
    uint64_t  product1[N] = {0};
    uint64_t  product2[N] = {0};
    uint64_t  product3[N] = {0};
    uint64_t  product4[N] = {0};
    uint64_t  product5[N] = {0};

    mpn_copyi(L(product0), L(pRawA), Bls12381Fq_N64); product0[N-1] = 0;

    np0 = Bls12381Fq_np * product0[0];
    product1[1] = mpn_addmul_1(L(product0), L(mq), N, np0);
    mpn_add(L(product1), L(product1), N, L(product0+1), N-1);

    np0 = Bls12381Fq_np * product1[0];
    product2[1] = mpn_addmul_1(L(product1), L(mq), N, np0);
    mpn_add(L(product2), L(product2), N, L(product1+1), N-1);

    np0 = Bls12381Fq_np * product2[0];
    product3[1] = mpn_addmul_1(L(product2), L(mq), N, np0);
    mpn_add(L(product3), L(product3), N, L(product2+1), N-1);

    np0 = Bls12381Fq_np * product3[0];
    product4[1] = mpn_addmul_1(L(product3), L(mq), N, np0);
    mpn_add(L(product4), L(product4), N, L(product3+1), N-1);

    np0 = Bls12381Fq_np * product4[0];
    product5[1] = mpn_addmul_1(L(product4), L(mq), N, np0);
    mpn_add(L(product5), L(product5), N, L(product4+1), N-1);

    np0 = Bls12381Fq_np * product5[0];
    mpn_addmul_1(L(product5), L(mq), N, np0);

    mpn_copyi(L(pRawResult), L(product5+1), Bls12381Fq_N64);

    if (mpn_cmp(L(pRawResult), L(mq), Bls12381Fq_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(mq), Bls12381Fq_N64);
    }
}

int Bls12381Fq_rawIsZero(const Bls12381FqRawElement rawA)
{
    return mpn_zero_p(L(rawA), Bls12381Fq_N64) ? 1 : 0;
}

int Bls12381Fq_rawCmp(Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    return mpn_cmp(L(pRawA), L(pRawB), Bls12381Fq_N64);
}

void Bls12381Fq_rawSwap(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA)
{
    Bls12381FqRawElement temp;

    Bls12381Fq_rawCopy(temp, pRawResult);
    Bls12381Fq_rawCopy(pRawResult, pRawA);
    Bls12381Fq_rawCopy(pRawA, temp);
}

void Bls12381Fq_rawCopyS2L(Bls12381FqRawElement pRawResult, int64_t val)
{
    pRawResult[0] = val;

    pRawResult[1] = 0;
    pRawResult[2] = 0;
    pRawResult[3] = 0;
    pRawResult[4] = 0;
    pRawResult[5] = 0;

    if (val < 0) {

        pRawResult[1] = -1;
        pRawResult[2] = -1;
        pRawResult[3] = -1;
        pRawResult[4] = -1;
        pRawResult[5] = -1;

        mpn_add_n(L(pRawResult), L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawAnd(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    mpn_and_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fq_N64);

    pRawResult[5] &= lboMask;

    if (mpn_cmp(L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawOr(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    mpn_ior_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fq_N64);

    pRawResult[5] &= lboMask;

    if (mpn_cmp(L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawXor(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB)
{
    mpn_xor_n(L(pRawResult), L(pRawA), L(pRawB), Bls12381Fq_N64);

    pRawResult[5] &= lboMask;

    if (mpn_cmp(L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawShl(Bls12381FqRawElement r, Bls12381FqRawElement a, uint64_t b)
{
    uint64_t bit_shift  = b % 64;
    uint64_t word_shift = b / 64;
    uint64_t word_count = Bls12381Fq_N64 - word_shift;

    mpn_copyi(L(r + word_shift), L(a), word_count);
    std::memset(r, 0, word_shift * sizeof(uint64_t));

    if (bit_shift)
    {
        mpn_lshift(L(r), L(r), Bls12381Fq_N64, bit_shift);
    }

    r[5] &= lboMask;

    if (mpn_cmp(L(r), L(Bls12381Fq_rawq), Bls12381Fq_N64) >= 0)
    {
        mpn_sub_n(L(r), L(r), L(Bls12381Fq_rawq), Bls12381Fq_N64);
    }
}

void Bls12381Fq_rawShr(Bls12381FqRawElement r, Bls12381FqRawElement a, uint64_t b)
{
    const uint64_t bit_shift  = b % 64;
    const uint64_t word_shift = b / 64;
    const uint64_t word_count = Bls12381Fq_N64 - word_shift;

    mpn_copyi(L(r), L(a + word_shift), word_count);
    std::memset(r + word_count, 0, word_shift * sizeof(uint64_t));

    if (bit_shift)
    {
        mpn_rshift(L(r), L(r), Bls12381Fq_N64, bit_shift);
    }
}

void Bls12381Fq_rawNot(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA)
{
    mpn_com(L(pRawResult), L(pRawA), Bls12381Fq_N64);

    pRawResult[5] &= lboMask;

    if (mpn_cmp(L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64) >= 0)
    {
        mpn_sub_n(L(pRawResult), L(pRawResult), L(Bls12381Fq_rawq), Bls12381Fq_N64);
    }
}
