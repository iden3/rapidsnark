#ifndef BLS12381FQ_ELEMENT_HPP
#define BLS12381FQ_ELEMENT_HPP

#include <cstdint>

#define Bls12381Fq_N64 6
#define Bls12381Fq_SHORT           0x00000000
#define Bls12381Fq_MONTGOMERY      0x40000000
#define Bls12381Fq_SHORTMONTGOMERY 0x40000000
#define Bls12381Fq_LONG            0x80000000
#define Bls12381Fq_LONGMONTGOMERY  0xC0000000

typedef uint64_t Bls12381FqRawElement[Bls12381Fq_N64];

typedef struct __attribute__((__packed__)) {
    int32_t shortVal;
    uint32_t type;
    Bls12381FqRawElement longVal;
} Bls12381FqElement;

typedef Bls12381FqElement *PBls12381FqElement;

#endif // BLS12381FQ_ELEMENT_HPP
