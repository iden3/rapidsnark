#ifndef TRANSCRIPT_HPP
#define TRANSCRIPT_HPP

#include <cstdint>
#include <stdexcept>
#include <vector>

#include "curve_utils.hpp"
#include "keccak256.hpp"

// The Fiat-Shamir transcript of snarkjs's PLONK and FFLONK: the challenge is
// the Keccak-256 hash of everything added since the last reset, read as a
// big-endian integer and reduced to the scalar field.
template <typename Engine>
class Keccak256Transcript {

    Engine &E;
    std::vector<uint8_t> data;

public:
    Keccak256Transcript(Engine &_E) : E(_E) { }

    void reset() {
        data.clear();
    }

    void addPolCommitment(typename Engine::G1PointAffine &commitment) {
        const size_t pos = data.size();
        data.resize(pos + 2 * sizeof(typename Engine::F1Element));
        CurveUtils::g1ToUncompressed(E, commitment, &data[pos]);
    }

    // The scalar is in Montgomery form.
    void addScalar(const typename Engine::FrElement &scalar) {
        const size_t pos = data.size();
        data.resize(pos + sizeof(typename Engine::FrElement));
        CurveUtils::toBigEndian(E.fr, scalar, &data[pos]);
    }

    void getChallenge(typename Engine::FrElement &challenge) {
        if (data.empty()) {
            throw std::runtime_error("Keccak256Transcript: No data to generate a transcript");
        }

        uint8_t hash[32];
        keccak256(data.data(), data.size(), hash);
        CurveUtils::fromBigEndianReduced(E.fr, challenge, hash, sizeof(hash));
    }
};

#endif // TRANSCRIPT_HPP
