#ifndef BLINDING_HPP
#define BLINDING_HPP

#include <cstdint>

#include "random_generator.hpp"

// Where a prover takes its blinding values from.
//
// A value is an integer below the order of the scalar field, given as the
// limbs of a field element. Whether a prover reads those limbs as an element
// or as the Montgomery form of one follows what snarkjs does at each use, so
// that the same values give the same proof.
//
// The library has one source, RandomBlinding. The tests have another that
// hands out given values, to compare proofs with snarkjs's. It is not here,
// so that nothing in the library can make a proof with known blinding values:
// such a proof gives away the witness.
template <typename Engine>
class BlindingSource {
public:
    virtual ~BlindingSource() { }

    virtual void next(typename Engine::FrElement &value) = 0;

protected:
    // a <= b, as integers.
    static bool lessOrEqual(const typename Engine::FrElement &a, const typename Engine::FrElement &b) {
        for (int i = Engine::Fr::N64 - 1; i >= 0; i--) {
            if (a.v[i] != b.v[i]) {
                return a.v[i] < b.v[i];
            }
        }
        return true;
    }

    // r - 1, as an integer.
    static void maxValue(Engine &E, typename Engine::FrElement &max) {
        E.fr.fromMontgomery(max, E.fr.negOne());
    }
};

// Uniform random values. This is what the prover uses.
template <typename Engine>
class RandomBlinding : public BlindingSource<Engine> {

    Engine &E;

public:
    RandomBlinding(Engine &_E) : E(_E) { }

    void next(typename Engine::FrElement &value) override {
        typename Engine::FrElement max;
        this->maxValue(E, max);

        const int topLimb = Engine::Fr::N64 - 1;
        const int topBits = Engine::Fr::MaxBits - 64 * topLimb;

        // Random bits of the size of r, tried again until they are below r.
        for (;;) {
            randombytes_buf((void *)value.v, sizeof(value.v));
            if (topBits < 64) {
                value.v[topLimb] &= (((uint64_t)1) << topBits) - 1;
            }
            if (this->lessOrEqual(value, max)) {
                return;
            }
        }
    }
};

#endif // BLINDING_HPP
