#ifndef CURVE_UTILS_HPP
#define CURVE_UTILS_HPP

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace AltBn128 { class Engine; }
namespace Bls12381 { class Engine; }

// The byte and JSON forms that snarkjs gives to field elements and curve
// points, and the names it gives to the curves.
namespace CurveUtils {

    template <typename Engine>
    struct CurveName;

    template <>
    struct CurveName<AltBn128::Engine> { static const char *name() { return "bn128"; } };

    template <>
    struct CurveName<Bls12381::Engine> { static const char *name() { return "bls12381"; } };

    // The integer a field element stands for, as big-endian bytes: as many
    // as the element takes in memory. The element is in Montgomery form.
    template <typename Field>
    void toBigEndian(Field &F, const typename Field::Element &a, uint8_t *out) {
        typename Field::Element n;
        F.fromMontgomery(n, a);

        const size_t size = sizeof(n.v);
        for (size_t i = 0; i < size; i++) {
            out[size - 1 - i] = (uint8_t)(n.v[i / 8] >> (8 * (i % 8)));
        }
    }

    // The field element, in Montgomery form, that a big-endian integer of any
    // size reduces to.
    template <typename Field>
    void fromBigEndianReduced(Field &F, typename Field::Element &r, const uint8_t *data, size_t size) {
        static const char digits[] = "0123456789abcdef";
        std::string hex;
        hex.reserve(2 * size);
        for (size_t i = 0; i < size; i++) {
            hex += digits[data[i] >> 4];
            hex += digits[data[i] & 15];
        }
        F.fromString(r, hex, 16);
    }

    // A G1 point as x then y, each big-endian. The point at infinity is all
    // zeros.
    template <typename Engine>
    void g1ToUncompressed(Engine &E, typename Engine::G1PointAffine &p, uint8_t *out) {
        const size_t n8q = sizeof(typename Engine::F1Element);

        if (E.g1.isZero(p)) {
            memset(out, 0, 2 * n8q);
            return;
        }
        toBigEndian(E.f1, p.x, out);
        toBigEndian(E.f1, p.y, out + n8q);
    }

    // A G1 point as snarkjs writes it in JSON: [x, y, "1"], or ["0", "1", "0"]
    // for the point at infinity.
    template <typename Engine>
    std::vector<std::string> g1ToJson(Engine &E, typename Engine::G1PointAffine &p) {
        if (E.g1.isZero(p)) {
            return { "0", "1", "0" };
        }
        return { E.f1.toString(p.x), E.f1.toString(p.y), "1" };
    }
}

#endif // CURVE_UTILS_HPP
