#ifndef BLS12381FR_ELEMENT_HPP
#define BLS12381FR_ELEMENT_HPP

#include <cstdint>

#define Bls12381Fr_N64 4
#define Bls12381Fr_SHORT           0x00000000
#define Bls12381Fr_MONTGOMERY      0x40000000
#define Bls12381Fr_SHORTMONTGOMERY 0x40000000
#define Bls12381Fr_LONG            0x80000000
#define Bls12381Fr_LONGMONTGOMERY  0xC0000000

typedef uint64_t Bls12381FrRawElement[Bls12381Fr_N64];

typedef struct __attribute__((__packed__)) {
    int32_t shortVal;
    uint32_t type;
    Bls12381FrRawElement longVal;
} Bls12381FrElement;

typedef Bls12381FrElement *PBls12381FrElement;

#endif // BLS12381FR_ELEMENT_HPP
