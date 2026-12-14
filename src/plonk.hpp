#ifndef PLONK_HPP
#define PLONK_HPP

#include <memory>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "binfile_utils.hpp"
#include "blinding.hpp"
#include "fft.hpp"
#include "zkey_utils.hpp"

// PLONK prover, compatible with snarkjs: it reads snarkjs's zkey and, given
// the same blinding values, gives the same proof as snarkjs's plonk_prove.js.
namespace Plonk {

    template <typename Engine>
    class Proof {
        Engine &E;
    public:
        typename Engine::G1PointAffine A;
        typename Engine::G1PointAffine B;
        typename Engine::G1PointAffine C;
        typename Engine::G1PointAffine Z;
        typename Engine::G1PointAffine T1;
        typename Engine::G1PointAffine T2;
        typename Engine::G1PointAffine T3;
        typename Engine::G1PointAffine Wxi;
        typename Engine::G1PointAffine Wxiw;

        typename Engine::FrElement eval_a;
        typename Engine::FrElement eval_b;
        typename Engine::FrElement eval_c;
        typename Engine::FrElement eval_s1;
        typename Engine::FrElement eval_s2;
        typename Engine::FrElement eval_zw;

        Proof(Engine &_E) : E(_E) { }

        // The proof as snarkjs writes it, its members in the same order.
        nlohmann::ordered_json toJson();
    };

    // The challenges of a proof, in Montgomery form, for tests.
    template <typename Engine>
    struct Challenges {
        typename Engine::FrElement beta;
        typename Engine::FrElement gamma;
        typename Engine::FrElement alpha;
        typename Engine::FrElement xi;
        typename Engine::FrElement v;
    };

    template <typename Engine>
    class Prover {

        typedef typename Engine::FrElement FrElement;
        typedef typename Engine::G1PointAffine G1PointAffine;

        Engine &E;

        u_int32_t nVars;
        u_int32_t nPublic;
        u_int32_t domainSize;
        u_int32_t power;
        u_int32_t nAdditions;
        u_int32_t nConstraints;

        FrElement k1;
        FrElement k2;

        // In the zkey file. Each polynomial is its domainSize coefficients
        // followed by its values at the 4 * domainSize roots of unity.
        G1PointAffine *commitQm;
        G1PointAffine *commitQl;
        G1PointAffine *commitQr;
        G1PointAffine *commitQo;
        G1PointAffine *commitQc;
        G1PointAffine *commitS1;
        G1PointAffine *commitS2;
        G1PointAffine *commitS3;

        const uint8_t *additions;
        const uint8_t *mapA;
        const uint8_t *mapB;
        const uint8_t *mapC;
        FrElement *polQm;
        FrElement *polQl;
        FrElement *polQr;
        FrElement *polQo;
        FrElement *polQc;
        FrElement *polSigma;
        FrElement *polLagrange;
        G1PointAffine *ptau;

        std::unique_ptr<FFT<typename Engine::Fr>> fft;

    public:
        // The zkey must outlive the prover, which reads from it.
        Prover(Engine &_E, ZKeyUtils::PlonkHeader &header, BinFileUtils::BinFile &zkey);

        // Number of values the witness must have.
        u_int32_t witnessSize() const { return nVars - nAdditions; }

        // The witness values are not in Montgomery form, as in a wtns file.
        // Throws when the witness does not satisfy the circuit.
        std::unique_ptr<Proof<Engine>> prove(
            const FrElement *wtns,
            BlindingSource<Engine> &blinding,
            Challenges<Engine> *challenges = NULL);
    };
}

#include "plonk.cpp"

#endif // PLONK_HPP
