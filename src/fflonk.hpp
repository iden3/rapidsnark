#ifndef FFLONK_HPP
#define FFLONK_HPP

#include <memory>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "binfile_utils.hpp"
#include "blinding.hpp"
#include "fft.hpp"
#include "zkey_utils.hpp"

// FFLONK prover, compatible with snarkjs: it reads snarkjs's zkey and, given
// the same blinding values, gives the same proof as snarkjs's fflonk_prove.js.
namespace Fflonk {

    template <typename Engine>
    class Proof {
        Engine &E;
    public:
        typename Engine::G1PointAffine C1;
        typename Engine::G1PointAffine C2;
        typename Engine::G1PointAffine W1;
        typename Engine::G1PointAffine W2;

        typename Engine::FrElement ql;
        typename Engine::FrElement qr;
        typename Engine::FrElement qm;
        typename Engine::FrElement qo;
        typename Engine::FrElement qc;
        typename Engine::FrElement s1;
        typename Engine::FrElement s2;
        typename Engine::FrElement s3;
        typename Engine::FrElement a;
        typename Engine::FrElement b;
        typename Engine::FrElement c;
        typename Engine::FrElement z;
        typename Engine::FrElement zw;
        typename Engine::FrElement t1w;
        typename Engine::FrElement t2w;
        typename Engine::FrElement inv;

        Proof(Engine &_E) : E(_E) { }

        // The proof as snarkjs writes it, its members in the same order.
        nlohmann::ordered_json toJson();
    };

    // The challenges of a proof, in Montgomery form, for tests.
    template <typename Engine>
    struct Challenges {
        typename Engine::FrElement beta;
        typename Engine::FrElement gamma;
        typename Engine::FrElement xiSeed;
        typename Engine::FrElement alpha;
        typename Engine::FrElement y;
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
        FrElement w3;
        FrElement w4;
        FrElement w8;
        FrElement wr;

        // In the zkey file. Each polynomial but C0 is its domainSize
        // coefficients followed by its values at the 4 * domainSize roots of
        // unity. C0 is 8 * domainSize coefficients.
        G1PointAffine *commitC0;

        const uint8_t *additions;
        const uint8_t *mapA;
        const uint8_t *mapB;
        const uint8_t *mapC;
        FrElement *polQl;
        FrElement *polQr;
        FrElement *polQm;
        FrElement *polQo;
        FrElement *polQc;
        FrElement *polSigma1;
        FrElement *polSigma2;
        FrElement *polSigma3;
        FrElement *polLagrange;
        FrElement *polC0;
        G1PointAffine *ptau;

        std::unique_ptr<FFT<typename Engine::Fr>> fft;

    public:
        // The zkey must outlive the prover, which reads from it.
        Prover(Engine &_E, ZKeyUtils::FflonkHeader &header, BinFileUtils::BinFile &zkey);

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

#include "fflonk.cpp"

#endif // FFLONK_HPP
