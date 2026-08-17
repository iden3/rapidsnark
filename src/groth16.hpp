#ifndef GROTH16_HPP
#define GROTH16_HPP

#include <string>
#include <array>
#include <vector>
#include <nlohmann/json.hpp>
using json = nlohmann::json;

#include "fft.hpp"

// The engines, for Groth16::PairingFamily. A file that verifies on one
// includes its header (alt_bn128.hpp, bls12_381.hpp).
namespace AltBn128 { class Engine; }
namespace Bls12381 { class Engine; }

namespace Groth16 {

    template <typename Engine>
    class Proof {
        Engine &E;
    public:
        typename Engine::G1PointAffine A;
        typename Engine::G2PointAffine B;
        typename Engine::G1PointAffine C;

        Proof(Engine &_E) : E(_E) { }
        std::string toJsonStr();
        json toJson();
        void fromJson(const json& proof);
    };

    template <typename Engine>
    class VerificationKey {
        Engine &E;
    public:
        typename Engine::G1PointAffine Alpha;
        typename Engine::G2PointAffine Beta;
        typename Engine::G2PointAffine Gamma;
        typename Engine::G2PointAffine Delta;
        std::vector<typename Engine::G1PointAffine> IC;

        VerificationKey(Engine &_E) : E(_E) { }
        void fromJson(const json& proof);
    };

 #pragma pack(push, 1)
    template <typename Engine>
    struct Coef {
        u_int32_t m;
        u_int32_t c;
        u_int32_t s;
        typename Engine::FrElement coef;
    };
#pragma pack(pop)

    template <typename Engine>
    class Prover {

        Engine &E;
        u_int32_t nVars;
        u_int32_t nPublic;
        u_int32_t domainSize;
        u_int64_t nCoefs;
        typename Engine::G1PointAffine &vk_alpha1;
        typename Engine::G1PointAffine &vk_beta1;
        typename Engine::G2PointAffine &vk_beta2;
        typename Engine::G1PointAffine &vk_delta1;
        typename Engine::G2PointAffine &vk_delta2;
        Coef<Engine> *coefs;
        typename Engine::G1PointAffine *pointsA;
        typename Engine::G1PointAffine *pointsB1;
        typename Engine::G2PointAffine *pointsB2;
        typename Engine::G1PointAffine *pointsC;
        typename Engine::G1PointAffine *pointsH;

        FFT<typename Engine::Fr> *fft;
        typename Engine::FrElement *cosetBR;
    public:
        Prover(
            Engine &_E, 
            u_int32_t _nVars, 
            u_int32_t _nPublic, 
            u_int32_t _domainSize, 
            u_int64_t _nCoefs, 
            typename Engine::G1PointAffine &_vk_alpha1,
            typename Engine::G1PointAffine &_vk_beta1,
            typename Engine::G2PointAffine &_vk_beta2,
            typename Engine::G1PointAffine &_vk_delta1,
            typename Engine::G2PointAffine &_vk_delta2,
            Coef<Engine> *_coefs, 
            typename Engine::G1PointAffine *_pointsA,
            typename Engine::G1PointAffine *_pointsB1,
            typename Engine::G2PointAffine *_pointsB2,
            typename Engine::G1PointAffine *_pointsC,
            typename Engine::G1PointAffine *_pointsH
        ) : 
            E(_E), 
            nVars(_nVars),
            nPublic(_nPublic),
            domainSize(_domainSize),
            nCoefs(_nCoefs),
            vk_alpha1(_vk_alpha1),
            vk_beta1(_vk_beta1),
            vk_beta2(_vk_beta2),
            vk_delta1(_vk_delta1),
            vk_delta2(_vk_delta2),
            coefs(_coefs),
            pointsA(_pointsA),
            pointsB1(_pointsB1),
            pointsB2(_pointsB2),
            pointsC(_pointsC),
            pointsH(_pointsH)
        {
            // The transforms only ever run at domainSize; the finer omega_2n
            // needed for the coset shift is derived directly instead of
            // paying for a roots table twice the transform size.
            fft = new FFT<typename Engine::Fr>(domainSize);

            // Coset shift ω_2n^BR(i) with the iFFT's 1/n folded in, indexed
            // in bit-reversed order for the permutation-free h pipeline.
            // Built once; reused by every proof of this prover.
            cosetBR = new typename Engine::FrElement[domainSize];

            u_int32_t domainPow = fft->log2(domainSize);

            typename Engine::FrElement w2n;
            fft->higherRootOfUnity(w2n, 1);

            const typename Engine::FrElement nInv = fft->nInv(domainPow);

            // One pass, no scratch array. Walking the exponent j upward lets
            // each power chain from the previous one, and folding 1/n into the
            // per-thread seed leaves a single multiply per element. The value is
            // stored at BR(j) rather than j: BR is an involution, so sequential
            // j fills exactly the bit-reversed table the h pipeline reads, and
            // it is a bijection, so threads owning disjoint j ranges write
            // disjoint slots.
            //
            // The previous form scanned the powers into a domainSize scratch
            // array and permuted in a second pass -- two multiplies per element,
            // and a second full-size table alive beside cosetBR (64 MB each at
            // 2^21).
            ThreadPool::defaultPool().parallelFor(0, domainSize, [&] (int begin, int end, int numThread) {
                if (begin >= end) return;

                u_int64_t k = begin;
                typename Engine::FrElement v;

                E.fr.exp(v, w2n, (uint8_t *)&k, sizeof(k));
                E.fr.mul(v, v, nInv);

                for (u_int64_t j = begin; j < (u_int64_t)end; j++) {
                    E.fr.copy(cosetBR[BR(j, domainPow)], v);
                    E.fr.mul(v, v, w2n);
                }
            });
        }

        ~Prover() {
            delete fft;
            delete [] cosetBR;
        }

        std::unique_ptr<Proof<Engine>> prove(typename Engine::FrElement *wtns);
    };

    template <typename Engine>
    std::unique_ptr<Prover<Engine>> makeProver(
        u_int32_t nVars, 
        u_int32_t nPublic, 
        u_int32_t domainSize, 
        u_int64_t nCoefs, 
        void *vk_alpha1,
        void *vk_beta1,
        void *vk_beta2,
        void *vk_delta1,
        void *vk_delta2,
        void *coefs,
        void *pointsA,
        void *pointsB1,
        void *pointsB2,
        void *pointsC,
        void *pointsH
    );

    // The families of pairing-friendly curves the verifier handles. Their
    // Miller loops, line placements and final exponentiations differ.
    struct BnPairing {};
    struct Bls12Pairing {};

    template <typename Engine>
    struct PairingFamily;

    template <>
    struct PairingFamily<AltBn128::Engine> { typedef BnPairing type; };

    template <>
    struct PairingFamily<Bls12381::Engine> { typedef Bls12Pairing type; };

    template <typename Engine>
    class Verifier {

        typedef std::vector<typename Engine::Fr::Element> InputsVector;
        typedef typename PairingFamily<Engine>::type Family;

        Engine &E;

    public:
        Verifier();

        // False also when a proof point is off the curve or outside the
        // prime-order subgroup.
        bool verify(
            Proof<Engine> &proof,
            InputsVector &inputs,
            VerificationKey<Engine> &key);

        // True when e(g1[0], g2[0]) * ... * e(g1[n-1], g2[n-1]) = 1. Pairs
        // with a point at infinity contribute 1.
        bool pairingCheck(
            std::vector<typename Engine::G1Point> &g1,
            std::vector<typename Engine::G2Point> &g2);

        // True when the point is on the curve and in the prime-order
        // subgroup. The point at infinity is.
        bool isValid(typename Engine::G1PointAffine &p);
        bool isValid(typename Engine::G2PointAffine &p);

    private:
        void initPairing(BnPairing);
        void initPairing(Bls12Pairing) {}

        typename Engine::F12Element miller(typename Engine::G2Point& b, typename Engine::G1Point& a, BnPairing);
        typename Engine::F12Element miller(typename Engine::G2Point& b, typename Engine::G1Point& a, Bls12Pairing);

        typename Engine::F12Element finalExponentiation(typename Engine::F12Element& in, BnPairing);
        typename Engine::F12Element finalExponentiation(typename Engine::F12Element& in, Bls12Pairing);

        void expByX(typename Engine::F12Element& r, typename Engine::F12Element& a, Bls12Pairing);

        void lineFunctionDouble(
            typename Engine::G2Point& r,
            typename Engine::G1PointAffine& q,
            typename Engine::F2Element& a,
            typename Engine::F2Element& b,
            typename Engine::F2Element& c,
            typename Engine::G2Point& rOut);

        void lineFunctionAdd(
            typename Engine::G2Point& r,
            typename Engine::G2PointAffine& p,
            typename Engine::G1PointAffine& q,
            typename Engine::F2Element& r2,
            typename Engine::F2Element& a,
            typename Engine::F2Element& b,
            typename Engine::F2Element& c,
            typename Engine::G2Point& rOut);

        void mulLine(
            typename Engine::F12Element& ret,
            typename Engine::F2Element& a,
            typename Engine::F2Element& b,
            typename Engine::F2Element& c,
            BnPairing);

        void mulLine(
            typename Engine::F12Element& ret,
            typename Engine::F2Element& a,
            typename Engine::F2Element& b,
            typename Engine::F2Element& c,
            Bls12Pairing);

    private:
        // BN254 only: Frobenius constants for the Miller loop's final steps.
        typename Engine::F2Element xiToPMinus1Over3;
        typename Engine::F2Element xiToPMinus1Over2;
        typename Engine::F1Element xiToPSquaredMinus1Over3;
    };
}


#include "groth16.cpp"

#endif
