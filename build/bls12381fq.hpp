#ifndef __BLS12381FQ_H
#define __BLS12381FQ_H

#include "bls12381fq_element.hpp"
#include <cstdint>
#include <string>
#include <gmp.h>

extern Bls12381FqElement Bls12381Fq_q;
extern Bls12381FqElement Bls12381Fq_R2;
extern Bls12381FqElement Bls12381Fq_R3;

#ifdef USE_ASM

#if defined(ARCH_X86_64)

extern "C" void Bls12381Fq_copy(PBls12381FqElement r, PBls12381FqElement a);
extern "C" void Bls12381Fq_copyn(PBls12381FqElement r, PBls12381FqElement a, int n);
extern "C" void Bls12381Fq_add(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_sub(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_neg(PBls12381FqElement r, PBls12381FqElement a);
extern "C" void Bls12381Fq_mul(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_square(PBls12381FqElement r, PBls12381FqElement a);
extern "C" void Bls12381Fq_band(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_bor(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_bxor(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_bnot(PBls12381FqElement r, PBls12381FqElement a);
extern "C" void Bls12381Fq_shl(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_shr(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_eq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_neq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_lt(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_gt(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_leq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_geq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_land(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_lor(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
extern "C" void Bls12381Fq_lnot(PBls12381FqElement r, PBls12381FqElement a);
extern "C" void Bls12381Fq_toNormal(PBls12381FqElement r, PBls12381FqElement a);
extern "C" void Bls12381Fq_toLongNormal(PBls12381FqElement r, PBls12381FqElement a);
extern "C" void Bls12381Fq_toMontgomery(PBls12381FqElement r, PBls12381FqElement a);

extern "C" int Bls12381Fq_isTrue(PBls12381FqElement pE);
extern "C" int Bls12381Fq_toInt(PBls12381FqElement pE);

extern "C" void Bls12381Fq_rawCopy(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
extern "C" void Bls12381Fq_rawSwap(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA);
extern "C" void Bls12381Fq_rawAdd(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB);
extern "C" void Bls12381Fq_rawSub(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB);
extern "C" void Bls12381Fq_rawNeg(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
extern "C" void Bls12381Fq_rawMMul(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB);
extern "C" void Bls12381Fq_rawMSquare(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
extern "C" void Bls12381Fq_rawMMul1(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, uint64_t pRawB);
extern "C" void Bls12381Fq_rawToMontgomery(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
extern "C" void Bls12381Fq_rawFromMontgomery(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
extern "C" int Bls12381Fq_rawIsEq(Bls12381FqRawElement const pRawA, const Bls12381FqRawElement pRawB);
extern "C" int Bls12381Fq_rawIsZero(const Bls12381FqRawElement pRawB);
extern "C" void Bls12381Fq_rawShl(Bls12381FqRawElement r, Bls12381FqRawElement a, uint64_t b);
extern "C" void Bls12381Fq_rawShr(Bls12381FqRawElement r, Bls12381FqRawElement a, uint64_t b);

extern "C" void Bls12381Fq_fail();

#elif defined(ARCH_ARM64)

           void Bls12381Fq_copy(PBls12381FqElement r, PBls12381FqElement a);
           void Bls12381Fq_mul(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_toNormal(PBls12381FqElement r, PBls12381FqElement a);

           void Bls12381Fq_toLongNormal(PBls12381FqElement r, PBls12381FqElement a);
           int  Bls12381Fq_isTrue(PBls12381FqElement pE);
           void Bls12381Fq_copyn(PBls12381FqElement r, PBls12381FqElement a, int n);
           void Bls12381Fq_lt(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           int  Bls12381Fq_toInt(PBls12381FqElement pE);
           void Bls12381Fq_shr(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_shl(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_band(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_bor(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_bxor(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_bnot(PBls12381FqElement r, PBls12381FqElement a);
           void Bls12381Fq_sub(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_eq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_neq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_add(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_gt(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_leq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_geq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_lor(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_lnot(PBls12381FqElement r, PBls12381FqElement a);
           void Bls12381Fq_land(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
           void Bls12381Fq_neg(PBls12381FqElement r, PBls12381FqElement a);
           void Bls12381Fq_toMontgomery(PBls12381FqElement r, PBls12381FqElement a);
           void Bls12381Fq_square(PBls12381FqElement r, PBls12381FqElement a);

extern "C" void Bls12381Fq_rawCopy(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
extern "C" void Bls12381Fq_rawSwap(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA);
extern "C" void Bls12381Fq_rawAdd(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB);
extern "C" void Bls12381Fq_rawSub(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB);
extern "C" void Bls12381Fq_rawNeg(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
extern "C" void Bls12381Fq_rawMMul(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB);
           void Bls12381Fq_rawMSquare(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
extern "C" void Bls12381Fq_rawMMul1(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, uint64_t pRawB);
           void Bls12381Fq_rawToMontgomery(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
extern "C" void Bls12381Fq_rawFromMontgomery(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
extern "C" int  Bls12381Fq_rawIsEq(const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB);
extern "C" int  Bls12381Fq_rawIsZero(const Bls12381FqRawElement pRawB);
           void Bls12381Fq_rawZero(Bls12381FqRawElement pRawResult);
extern "C" void Bls12381Fq_rawCopyS2L(Bls12381FqRawElement pRawResult, int64_t val);
extern "C" void Bls12381Fq_rawAddLS(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, uint64_t rawB);
extern "C" void Bls12381Fq_rawSubSL(Bls12381FqRawElement pRawResult, uint64_t rawA, Bls12381FqRawElement pRawB);
extern "C" void Bls12381Fq_rawSubLS(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, uint64_t rawB);
extern "C" void Bls12381Fq_rawNegLS(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, uint64_t rawB);
extern "C" int  Bls12381Fq_rawCmp(Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB);
extern "C" void Bls12381Fq_rawAnd(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB);
extern "C" void Bls12381Fq_rawOr(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB);
extern "C" void Bls12381Fq_rawXor(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB);
extern "C" void Bls12381Fq_rawShl(Bls12381FqRawElement r, Bls12381FqRawElement a, uint64_t b);
extern "C" void Bls12381Fq_rawShr(Bls12381FqRawElement r, Bls12381FqRawElement a, uint64_t b);
extern "C" void Bls12381Fq_rawNot(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA);
extern "C" void Bls12381Fq_rawSubRegular(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB);

           void Bls12381Fq_fail();
           void Bls12381Fq_longErr();

#endif

#else


void Bls12381Fq_copy(PBls12381FqElement r, PBls12381FqElement a);
void Bls12381Fq_mul(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_toNormal(PBls12381FqElement r, PBls12381FqElement a);

void Bls12381Fq_toLongNormal(PBls12381FqElement r, PBls12381FqElement a);
int Bls12381Fq_isTrue(PBls12381FqElement pE);
void Bls12381Fq_copyn(PBls12381FqElement r, PBls12381FqElement a, int n);
void Bls12381Fq_lt(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
int Bls12381Fq_toInt(PBls12381FqElement pE);
void Bls12381Fq_shl(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_shr(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_band(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_bor(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_bxor(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_bnot(PBls12381FqElement r, PBls12381FqElement a);
void Bls12381Fq_sub(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_eq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_neq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_add(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_gt(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_leq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_geq(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_lor(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_lnot(PBls12381FqElement r, PBls12381FqElement a);
void Bls12381Fq_land(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_neg(PBls12381FqElement r, PBls12381FqElement a);
void Bls12381Fq_toMontgomery(PBls12381FqElement r, PBls12381FqElement a);
void Bls12381Fq_square(PBls12381FqElement r, PBls12381FqElement a);

void Bls12381Fq_rawCopy(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
void Bls12381Fq_rawSwap(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA);
void Bls12381Fq_rawAdd(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB);
void Bls12381Fq_rawSub(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB);
void Bls12381Fq_rawNeg(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
void Bls12381Fq_rawMMul(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB);
void Bls12381Fq_rawMSquare(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
void Bls12381Fq_rawMMul1(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA, uint64_t pRawB);
void Bls12381Fq_rawToMontgomery(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
void Bls12381Fq_rawFromMontgomery(Bls12381FqRawElement pRawResult, const Bls12381FqRawElement pRawA);
int Bls12381Fq_rawIsEq(const Bls12381FqRawElement pRawA, const Bls12381FqRawElement pRawB);
int Bls12381Fq_rawIsZero(const Bls12381FqRawElement pRawB);
void Bls12381Fq_rawZero(Bls12381FqRawElement pRawResult);
void Bls12381Fq_rawCopyS2L(Bls12381FqRawElement pRawResult, int64_t val);
void Bls12381Fq_rawAddLS(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, uint64_t rawB);
void Bls12381Fq_rawSubSL(Bls12381FqRawElement pRawResult, uint64_t rawA, Bls12381FqRawElement pRawB);
void Bls12381Fq_rawSubLS(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, uint64_t rawB);
void Bls12381Fq_rawNegLS(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, uint64_t rawB);
int  Bls12381Fq_rawCmp(Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB);
void Bls12381Fq_rawAnd(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB);
void Bls12381Fq_rawOr(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB);
void Bls12381Fq_rawXor(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB);
void Bls12381Fq_rawShl(Bls12381FqRawElement r, Bls12381FqRawElement a, uint64_t b);
void Bls12381Fq_rawShr(Bls12381FqRawElement r, Bls12381FqRawElement a, uint64_t b);
void Bls12381Fq_rawNot(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA);
void Bls12381Fq_rawSubRegular(Bls12381FqRawElement pRawResult, Bls12381FqRawElement pRawA, Bls12381FqRawElement pRawB);

void Bls12381Fq_fail();
void Bls12381Fq_longErr();

#endif

// Pending functions to convert

void Bls12381Fq_str2element(PBls12381FqElement pE, char const*s);
char *Bls12381Fq_element2str(PBls12381FqElement pE);
void Bls12381Fq_idiv(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_mod(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_inv(PBls12381FqElement r, PBls12381FqElement a);
void Bls12381Fq_div(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);
void Bls12381Fq_pow(PBls12381FqElement r, PBls12381FqElement a, PBls12381FqElement b);

class RawBls12381Fq {

public:
    const static int N64 = Bls12381Fq_N64;
    const static int MaxBits = 381;


    struct Element {
        Bls12381FqRawElement v;
    };

private:
    Element fZero;
    Element fOne;
    Element fNegOne;

public:

    RawBls12381Fq();
    ~RawBls12381Fq();

    const Element &zero() { return fZero; }
    const Element &one() { return fOne; }
    const Element &negOne() { return fNegOne; }
    Element set(int value);
    void set(Element &r, int value);

    void fromString(Element &r, const std::string &n, uint32_t radix = 10);
    std::string toString(const Element &a, uint32_t radix = 10);

    void inline copy(Element &r, const Element &a) { Bls12381Fq_rawCopy(r.v, a.v); }
    void inline swap(Element &a, Element &b) { Bls12381Fq_rawSwap(a.v, b.v); }
    void inline add(Element &r, const Element &a, const Element &b) { Bls12381Fq_rawAdd(r.v, a.v, b.v); }
    void inline sub(Element &r, const Element &a, const Element &b) { Bls12381Fq_rawSub(r.v, a.v, b.v); }
    void inline mul(Element &r, const Element &a, const Element &b) { Bls12381Fq_rawMMul(r.v, a.v, b.v); }

    Element inline add(const Element &a, const Element &b) { Element r; Bls12381Fq_rawAdd(r.v, a.v, b.v); return r;}
    Element inline sub(const Element &a, const Element &b) { Element r; Bls12381Fq_rawSub(r.v, a.v, b.v); return r;}
    Element inline mul(const Element &a, const Element &b) { Element r; Bls12381Fq_rawMMul(r.v, a.v, b.v); return r;}

    Element inline neg(const Element &a) { Element r; Bls12381Fq_rawNeg(r.v, a.v); return r; }
    Element inline square(const Element &a) { Element r; Bls12381Fq_rawMSquare(r.v, a.v); return r; }

    Element inline add(int a, const Element &b) { return add(set(a), b);}
    Element inline sub(int a, const Element &b) { return sub(set(a), b);}
    Element inline mul(int a, const Element &b) { return mul(set(a), b);}

    Element inline add(const Element &a, int b) { return add(a, set(b));}
    Element inline sub(const Element &a, int b) { return sub(a, set(b));}
    Element inline mul(const Element &a, int b) { return mul(a, set(b));}

    void inline mul1(Element &r, const Element &a, uint64_t b) { Bls12381Fq_rawMMul1(r.v, a.v, b); }
    void inline neg(Element &r, const Element &a) { Bls12381Fq_rawNeg(r.v, a.v); }
    void inline square(Element &r, const Element &a) { Bls12381Fq_rawMSquare(r.v, a.v); }
    void inv(Element &r, const Element &a);
    void div(Element &r, const Element &a, const Element &b);
    void exp(Element &r, const Element &base, uint8_t* scalar, unsigned int scalarSize);

    void inline toMontgomery(Element &r, const Element &a) { Bls12381Fq_rawToMontgomery(r.v, a.v); }
    void inline fromMontgomery(Element &r, const Element &a) { Bls12381Fq_rawFromMontgomery(r.v, a.v); }
    int inline eq(const Element &a, const Element &b) { return Bls12381Fq_rawIsEq(a.v, b.v); }
    int inline isZero(const Element &a) { return Bls12381Fq_rawIsZero(a.v); }

    void toMpz(mpz_t r, const Element &a);
    void fromMpz(Element &a, const mpz_t r);

    int toRprBE(const Element &element, uint8_t *data, int bytes);
    int fromRprBE(Element &element, const uint8_t *data, int bytes);

    int bytes ( void ) { return Bls12381Fq_N64 * 8; }


    void fromUI(Element &r, unsigned long int v);

    static RawBls12381Fq field;

};

#endif // __BLS12381FQ_H
