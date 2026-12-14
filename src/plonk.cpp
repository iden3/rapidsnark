#include <cstring>
#include <stdexcept>

#include "curve_utils.hpp"
#include "misc.hpp"
#include "polynomial.hpp"
#include "transcript.hpp"

// The prover follows snarkjs's plonk_prove.js step by step, and names things
// as it does, so that the two can be read side by side. It implements
// https://eprint.iacr.org/2019/953.pdf, section 8.4.

namespace Plonk {

template <typename Engine>
nlohmann::ordered_json Proof<Engine>::toJson() {
    nlohmann::ordered_json p;

    p["A"] = CurveUtils::g1ToJson(E, A);
    p["B"] = CurveUtils::g1ToJson(E, B);
    p["C"] = CurveUtils::g1ToJson(E, C);
    p["Z"] = CurveUtils::g1ToJson(E, Z);
    p["T1"] = CurveUtils::g1ToJson(E, T1);
    p["T2"] = CurveUtils::g1ToJson(E, T2);
    p["T3"] = CurveUtils::g1ToJson(E, T3);
    p["Wxi"] = CurveUtils::g1ToJson(E, Wxi);
    p["Wxiw"] = CurveUtils::g1ToJson(E, Wxiw);

    p["eval_a"] = E.fr.toString(eval_a);
    p["eval_b"] = E.fr.toString(eval_b);
    p["eval_c"] = E.fr.toString(eval_c);
    p["eval_s1"] = E.fr.toString(eval_s1);
    p["eval_s2"] = E.fr.toString(eval_s2);
    p["eval_zw"] = E.fr.toString(eval_zw);

    p["protocol"] = "plonk";
    p["curve"] = CurveUtils::CurveName<Engine>::name();

    return p;
}

// A 32-bit little-endian number at any alignment.
static inline u_int32_t readU32(const uint8_t *p) {
    return (u_int32_t)p[0] | ((u_int32_t)p[1] << 8) | ((u_int32_t)p[2] << 16) | ((u_int32_t)p[3] << 24);
}

// Products of blinded polynomials at a point of the extended domain.
//
// A blinded polynomial is a(X) + ap(X) Z_H(X), with Z_H = X^n - 1. On the 4n
// points of the extended domain Z_H takes four values only, by the point's
// index modulo 4. A product is kept as r + rz Z_H: r is the product of the
// unblinded parts, and rz gathers the rest, with the powers of Z_H above the
// first replaced by their values at the point (the tables Z1, Z2 and Z3).
// This is snarkjs's MulZ.
template <typename Engine>
struct MulZ {
    typedef typename Engine::FrElement FrElement;

    Engine &E;
    FrElement Z1[4];
    FrElement Z2[4];
    FrElement Z3[4];

    // w4 is the primitive fourth root of unity.
    MulZ(Engine &_E, const FrElement &w4) : E(_E) {
        FrElement two, negTwo, four, negEight, twoW4;

        E.fr.add(two, E.fr.one(), E.fr.one());
        E.fr.neg(negTwo, two);
        E.fr.add(four, two, two);
        E.fr.add(negEight, four, four);
        E.fr.neg(negEight, negEight);
        E.fr.mul(twoW4, two, w4);

        Z1[0] = E.fr.zero();
        E.fr.add(Z1[1], E.fr.negOne(), w4);
        Z1[2] = negTwo;
        E.fr.sub(Z1[3], E.fr.negOne(), w4);

        Z2[0] = E.fr.zero();
        E.fr.neg(Z2[1], twoW4);
        Z2[2] = four;
        Z2[3] = twoW4;

        Z3[0] = E.fr.zero();
        E.fr.add(Z3[1], two, twoW4);
        Z3[2] = negEight;
        E.fr.sub(Z3[3], two, twoW4);
    }

    void mul2(FrElement &r, FrElement &rz,
              const FrElement &a, const FrElement &b,
              const FrElement &ap, const FrElement &bp, int p)
    {
        FrElement a_b, a_bp, ap_b, ap_bp, t;

        E.fr.mul(a_b, a, b);
        E.fr.mul(a_bp, a, bp);
        E.fr.mul(ap_b, ap, b);
        E.fr.mul(ap_bp, ap, bp);

        r = a_b;

        E.fr.add(rz, a_bp, ap_b);
        if (p) {
            E.fr.mul(t, Z1[p], ap_bp);
            E.fr.add(rz, rz, t);
        }
    }

    void mul4(FrElement &r, FrElement &rz,
              const FrElement &a, const FrElement &b, const FrElement &c, const FrElement &d,
              const FrElement &ap, const FrElement &bp, const FrElement &cp, const FrElement &dp, int p)
    {
        FrElement a_b, a_bp, ap_b, ap_bp, c_d, c_dp, cp_d, cp_dp, t;

        E.fr.mul(a_b, a, b);
        E.fr.mul(a_bp, a, bp);
        E.fr.mul(ap_b, ap, b);
        E.fr.mul(ap_bp, ap, bp);

        E.fr.mul(c_d, c, d);
        E.fr.mul(c_dp, c, dp);
        E.fr.mul(cp_d, cp, d);
        E.fr.mul(cp_dp, cp, dp);

        E.fr.mul(r, a_b, c_d);

        FrElement a0;
        E.fr.mul(a0, ap_b, c_d);
        E.fr.mul(t, a_bp, c_d);
        E.fr.add(a0, a0, t);
        E.fr.mul(t, a_b, cp_d);
        E.fr.add(a0, a0, t);
        E.fr.mul(t, a_b, c_dp);
        E.fr.add(a0, a0, t);

        rz = a0;
        if (!p) {
            return;
        }

        FrElement a1;
        E.fr.mul(a1, ap_bp, c_d);
        E.fr.mul(t, ap_b, cp_d);
        E.fr.add(a1, a1, t);
        E.fr.mul(t, ap_b, c_dp);
        E.fr.add(a1, a1, t);
        E.fr.mul(t, a_bp, cp_d);
        E.fr.add(a1, a1, t);
        E.fr.mul(t, a_bp, c_dp);
        E.fr.add(a1, a1, t);
        E.fr.mul(t, a_b, cp_dp);
        E.fr.add(a1, a1, t);

        FrElement a2;
        E.fr.mul(a2, a_bp, cp_dp);
        E.fr.mul(t, ap_b, cp_dp);
        E.fr.add(a2, a2, t);
        E.fr.mul(t, ap_bp, c_dp);
        E.fr.add(a2, a2, t);
        E.fr.mul(t, ap_bp, cp_d);
        E.fr.add(a2, a2, t);

        FrElement a3;
        E.fr.mul(a3, ap_bp, cp_dp);

        E.fr.mul(t, Z1[p], a1);
        E.fr.add(rz, rz, t);
        E.fr.mul(t, Z2[p], a2);
        E.fr.add(rz, rz, t);
        E.fr.mul(t, Z3[p], a3);
        E.fr.add(rz, rz, t);
    }
};

template <typename Engine>
Prover<Engine>::Prover(Engine &_E, ZKeyUtils::PlonkHeader &header, BinFileUtils::BinFile &zkey) :
    E(_E),
    nVars(header.nVars),
    nPublic(header.nPublic),
    domainSize(header.domainSize),
    power(0),
    nAdditions(header.nAdditions),
    nConstraints(header.nConstraints)
{
    if (header.n8q != sizeof(typename Engine::F1Element) || header.n8r != sizeof(FrElement)) {
        throw std::invalid_argument("zkey curve not supported");
    }

    // The loops of the thread pool count with an int, up to 4 * domainSize.
    if (domainSize > ((u_int32_t)1 << 28)) {
        throw std::invalid_argument("The circuit is too large: its domain has more than 2^28 points");
    }

    while (((u_int64_t)1 << power) < domainSize) {
        power++;
    }

    memcpy((void *)&k1, header.k1, sizeof(FrElement));
    memcpy((void *)&k2, header.k2, sizeof(FrElement));

    commitQm = (G1PointAffine *)header.Qm;
    commitQl = (G1PointAffine *)header.Ql;
    commitQr = (G1PointAffine *)header.Qr;
    commitQo = (G1PointAffine *)header.Qo;
    commitQc = (G1PointAffine *)header.Qc;
    commitS1 = (G1PointAffine *)header.S1;
    commitS2 = (G1PointAffine *)header.S2;
    commitS3 = (G1PointAffine *)header.S3;

    additions = (const uint8_t *)zkey.getSectionData(ZKeyUtils::PLONK_ADDITIONS_SECTION);
    mapA = (const uint8_t *)zkey.getSectionData(ZKeyUtils::PLONK_A_MAP_SECTION);
    mapB = (const uint8_t *)zkey.getSectionData(ZKeyUtils::PLONK_B_MAP_SECTION);
    mapC = (const uint8_t *)zkey.getSectionData(ZKeyUtils::PLONK_C_MAP_SECTION);

    polQm = (FrElement *)zkey.getSectionData(ZKeyUtils::PLONK_QM_SECTION);
    polQl = (FrElement *)zkey.getSectionData(ZKeyUtils::PLONK_QL_SECTION);
    polQr = (FrElement *)zkey.getSectionData(ZKeyUtils::PLONK_QR_SECTION);
    polQo = (FrElement *)zkey.getSectionData(ZKeyUtils::PLONK_QO_SECTION);
    polQc = (FrElement *)zkey.getSectionData(ZKeyUtils::PLONK_QC_SECTION);
    polSigma = (FrElement *)zkey.getSectionData(ZKeyUtils::PLONK_SIGMA_SECTION);
    polLagrange = (FrElement *)zkey.getSectionData(ZKeyUtils::PLONK_LAGRANGE_SECTION);
    ptau = (G1PointAffine *)zkey.getSectionData(ZKeyUtils::PLONK_PTAU_SECTION);

    fft.reset(new FFT<typename Engine::Fr>((u_int64_t)domainSize * 4));
}

template <typename Engine>
std::unique_ptr<Proof<Engine>> Prover<Engine>::prove(
    const FrElement *wtns,
    BlindingSource<Engine> &blinding,
    Challenges<Engine> *challenges)
{
    typedef std::vector<FrElement> Poly;

    ThreadPool &threadPool = ThreadPool::defaultPool();

    const u_int64_t n = domainSize;
    const u_int64_t n4 = 4 * n;
    const u_int32_t nWitness = nVars - nAdditions;
    const FrElement zero = E.fr.zero();
    const FrElement one = E.fr.one();

    // Fr.w[power] in snarkjs: the generator of the domain.
    const FrElement omega = fft->root(power, 1);

    // The polynomials of the zkey: coefficients, then values on the extended domain.
    const FrElement *evalQm = polQm + n;
    const FrElement *evalQl = polQl + n;
    const FrElement *evalQr = polQr + n;
    const FrElement *evalQo = polQo + n;
    const FrElement *evalQc = polQc + n;
    const FrElement *polSigma1 = polSigma;
    const FrElement *polSigma2 = polSigma + 5 * n;
    const FrElement *polSigma3 = polSigma + 10 * n;
    const FrElement *evalSigma1 = polSigma1 + n;
    const FrElement *evalSigma2 = polSigma2 + n;
    const FrElement *evalSigma3 = polSigma3 + n;
    // The first Lagrange polynomial, L1, is in the key also when the circuit
    // has no public signals.
    const FrElement *evalL1 = polLagrange + n;

    std::unique_ptr<Proof<Engine>> proof(new Proof<Engine>(E));
    Keccak256Transcript<Engine> transcript(E);

    // The signals the setup added: each is a linear combination of two others.
    Poly internalWitness(nAdditions, zero);

    // The first witness element is not used in PLONK. snarkjs sets it to zero.
    auto getWitness = [&] (u_int32_t idx) -> FrElement {
        FrElement w = zero;

        if (idx == 0) {
            return w;
        }
        if (idx < nWitness) {
            memcpy((void *)&w, (const void *)(wtns + idx), sizeof(w));
        } else if (idx < nVars) {
            w = internalWitness[idx - nWitness];
        }
        return w;
    };

    {
        const size_t sAddition = 8 + 2 * sizeof(FrElement);

        for (u_int32_t i = 0; i < nAdditions; i++) {
            const uint8_t *addition = additions + (size_t)i * sAddition;
            FrElement factor1, factor2, t1, t2;

            memcpy((void *)&factor1, addition + 8, sizeof(FrElement));
            memcpy((void *)&factor2, addition + 8 + sizeof(FrElement), sizeof(FrElement));

            // The factors are in Montgomery form and the witness is not, so
            // neither is the result.
            E.fr.mul(t1, factor1, getWitness(readU32(addition)));
            E.fr.mul(t2, factor2, getWitness(readU32(addition + 4)));
            E.fr.add(internalWitness[i], t1, t2);
        }
    }

    // The values of a polynomial on the extended domain.
    auto extend = [&] (Poly &evaluations, const Poly &polynomial) {
        evaluations.assign(n4, zero);
        std::copy(polynomial.begin(), polynomial.end(), evaluations.begin());
        fft->fft(evaluations.data(), n4);
    };

    ///////////////
    // ROUND 1
    ///////////////

    // STEP 1.1 - Blinding scalars (b1, ..., b11). snarkjs takes their limbs
    // as elements in Montgomery form.
    FrElement b[12];
    for (int i = 1; i <= 11; i++) {
        blinding.next(b[i]);
    }

    // STEP 1.2 - Wire polynomials a(X), b(X) and c(X)
    Poly bufA(n, zero);
    Poly bufB(n, zero);
    Poly bufC(n, zero);

    threadPool.parallelFor(0, nConstraints, [&] (int64_t begin, int64_t end, uint64_t idThread) {
        for (int64_t i = begin; i < end; i++) {
            E.fr.toMontgomery(bufA[i], getWitness(readU32(mapA + 4 * i)));
            E.fr.toMontgomery(bufB[i], getWitness(readU32(mapB + 4 * i)));
            E.fr.toMontgomery(bufC[i], getWitness(readU32(mapC + 4 * i)));
        }
    });

    Poly polA(bufA);
    Poly polB(bufB);
    Poly polC(bufC);
    fft->ifft(polA.data(), n);
    fft->ifft(polB.data(), n);
    fft->ifft(polC.data(), n);

    Poly evalA, evalB, evalC;
    extend(evalA, polA);
    extend(evalB, polB);
    extend(evalC, polC);

    Polynomial::blind(E, polA, Poly({ b[2], b[1] }));
    Polynomial::blind(E, polB, Poly({ b[4], b[3] }));
    Polynomial::blind(E, polC, Poly({ b[6], b[5] }));

    // STEP 1.3 - [a]_1, [b]_1, [c]_1
    Polynomial::commit(E, proof->A, polA, ptau);
    Polynomial::commit(E, proof->B, polB, ptau);
    Polynomial::commit(E, proof->C, polC, ptau);

    ///////////////
    // ROUND 2
    ///////////////

    // STEP 2.1 - Permutation challenges beta and gamma
    FrElement beta, gamma;

    transcript.reset();
    transcript.addPolCommitment(*commitQm);
    transcript.addPolCommitment(*commitQl);
    transcript.addPolCommitment(*commitQr);
    transcript.addPolCommitment(*commitQo);
    transcript.addPolCommitment(*commitQc);
    transcript.addPolCommitment(*commitS1);
    transcript.addPolCommitment(*commitS2);
    transcript.addPolCommitment(*commitS3);
    for (u_int32_t i = 0; i < nPublic; i++) {
        transcript.addScalar(bufA[i]);
    }
    transcript.addPolCommitment(proof->A);
    transcript.addPolCommitment(proof->B);
    transcript.addPolCommitment(proof->C);
    transcript.getChallenge(beta);

    transcript.reset();
    transcript.addScalar(beta);
    transcript.getChallenge(gamma);

    // STEP 2.2 - Permutation polynomial z(X)
    Poly polZ(n);
    Poly evalZ;
    {
        Poly den(n);
        Poly &num = polZ;

        // num[i] = (a + beta w^i + gamma)(b + beta k1 w^i + gamma)(c + beta k2 w^i + gamma)
        // den[i] = (a + beta sigma1 + gamma)(b + beta sigma2 + gamma)(c + beta sigma3 + gamma)
        threadPool.parallelFor(0, n, [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t i = begin; i < end; i++) {
                const FrElement &a = bufA[i];
                const FrElement &bb = bufB[i];
                const FrElement &c = bufC[i];
                FrElement betaw, t, f1, f2, f3;

                E.fr.mul(betaw, beta, fft->root(power, i));

                E.fr.add(f1, a, betaw);
                E.fr.add(f1, f1, gamma);

                E.fr.mul(t, k1, betaw);
                E.fr.add(f2, bb, t);
                E.fr.add(f2, f2, gamma);

                E.fr.mul(t, k2, betaw);
                E.fr.add(f3, c, t);
                E.fr.add(f3, f3, gamma);

                E.fr.mul(t, f2, f3);
                E.fr.mul(num[i], f1, t);

                E.fr.mul(t, evalSigma1[i * 4], beta);
                E.fr.add(f1, a, t);
                E.fr.add(f1, f1, gamma);

                E.fr.mul(t, evalSigma2[i * 4], beta);
                E.fr.add(f2, bb, t);
                E.fr.add(f2, f2, gamma);

                E.fr.mul(t, evalSigma3[i * 4], beta);
                E.fr.add(f3, c, t);
                E.fr.add(f3, f3, gamma);

                E.fr.mul(t, f2, f3);
                E.fr.mul(den[i], f1, t);
            }
        });

        // Running products: position i takes the product of the terms
        // before i, and position 0 the product of them all.
        FrElement accNum = one;
        FrElement accDen = one;
        for (u_int64_t i = 0; i < n; i++) {
            FrElement t = num[i];
            num[i] = accNum;
            E.fr.mul(accNum, accNum, t);

            t = den[i];
            den[i] = accDen;
            E.fr.mul(accDen, accDen, t);
        }
        num[0] = accNum;
        den[0] = accDen;

        Polynomial::batchInverse(E, den);

        threadPool.parallelFor(0, n, [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t i = begin; i < end; i++) {
                E.fr.mul(num[i], num[i], den[i]);
            }
        });

        if (!E.fr.eq(num[0], one)) {
            throw std::runtime_error("Copy constraints does not match");
        }
    }

    fft->ifft(polZ.data(), n);
    extend(evalZ, polZ);
    Polynomial::blind(E, polZ, Poly({ b[9], b[8], b[7] }));

    // STEP 2.3 - [z]_1
    Polynomial::commit(E, proof->Z, polZ, ptau);

    ///////////////
    // ROUND 3
    ///////////////

    // STEP 3.1 - Quotient challenge alpha
    FrElement alpha, alpha2;

    transcript.reset();
    transcript.addScalar(beta);
    transcript.addScalar(gamma);
    transcript.addPolCommitment(proof->Z);
    transcript.getChallenge(alpha);
    E.fr.square(alpha2, alpha);

    // STEP 3.2 - Quotient polynomial t(X). On the extended domain the
    // numerator is kept as T + Tz Z_H, the second part gathering the terms
    // that the blinding adds (see MulZ).
    Poly polT(n4);
    Poly polTz(n4);
    {
        MulZ<Engine> mulZ(E, fft->root(2, 1));

        threadPool.parallelFor(0, n4, [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t i = begin; i < end; i++) {
                const int p = (int)(i % 4);
                const FrElement &w = fft->root(power + 2, i);

                const FrElement &a = evalA[i];
                const FrElement &bb = evalB[i];
                const FrElement &c = evalC[i];
                const FrElement &z = evalZ[i];
                const FrElement &zw = evalZ[(i + 4) % n4];

                FrElement t;

                // The blinding parts of a, b, c, z and z(X omega) at w.
                FrElement ap, bp, cp, zp, zWp, w2, wW, wW2;

                E.fr.mul(ap, b[1], w);
                E.fr.add(ap, b[2], ap);
                E.fr.mul(bp, b[3], w);
                E.fr.add(bp, b[4], bp);
                E.fr.mul(cp, b[5], w);
                E.fr.add(cp, b[6], cp);

                E.fr.square(w2, w);
                E.fr.mul(zp, b[7], w2);
                E.fr.mul(t, b[8], w);
                E.fr.add(zp, zp, t);
                E.fr.add(zp, zp, b[9]);

                E.fr.mul(wW, w, omega);
                E.fr.square(wW2, wW);
                E.fr.mul(zWp, b[7], wW2);
                E.fr.mul(t, b[8], wW);
                E.fr.add(zWp, zWp, t);
                E.fr.add(zWp, zWp, b[9]);

                // e1 := a(X)b(X)qM(X) + a(X)qL(X) + b(X)qR(X) + c(X)qO(X) + PI(X) + qC(X)
                // PI(X) is added below, to the coefficients.
                FrElement e1, e1z;
                mulZ.mul2(e1, e1z, a, bb, ap, bp, p);
                E.fr.mul(e1, e1, evalQm[i]);
                E.fr.mul(e1z, e1z, evalQm[i]);

                E.fr.mul(t, a, evalQl[i]);
                E.fr.add(e1, e1, t);
                E.fr.mul(t, ap, evalQl[i]);
                E.fr.add(e1z, e1z, t);

                E.fr.mul(t, bb, evalQr[i]);
                E.fr.add(e1, e1, t);
                E.fr.mul(t, bp, evalQr[i]);
                E.fr.add(e1z, e1z, t);

                E.fr.mul(t, c, evalQo[i]);
                E.fr.add(e1, e1, t);
                E.fr.mul(t, cp, evalQo[i]);
                E.fr.add(e1z, e1z, t);

                E.fr.add(e1, e1, evalQc[i]);

                // e2 := alpha[(a(X) + beta X + gamma)(b(X) + beta k1 X + gamma)(c(X) + beta k2 X + gamma)z(X)]
                FrElement betaw, e2a, e2b, e2c, e2, e2z;
                E.fr.mul(betaw, beta, w);

                E.fr.add(e2a, a, betaw);
                E.fr.add(e2a, e2a, gamma);

                E.fr.mul(t, betaw, k1);
                E.fr.add(e2b, bb, t);
                E.fr.add(e2b, e2b, gamma);

                E.fr.mul(t, betaw, k2);
                E.fr.add(e2c, c, t);
                E.fr.add(e2c, e2c, gamma);

                mulZ.mul4(e2, e2z, e2a, e2b, e2c, z, ap, bp, cp, zp, p);
                E.fr.mul(e2, e2, alpha);
                E.fr.mul(e2z, e2z, alpha);

                // e3 := alpha[(a(X) + beta s1(X) + gamma)(b(X) + beta s2(X) + gamma)(c(X) + beta s3(X) + gamma)z(X omega)]
                FrElement e3a, e3b, e3c, e3, e3z;

                E.fr.mul(t, beta, evalSigma1[i]);
                E.fr.add(e3a, a, t);
                E.fr.add(e3a, e3a, gamma);

                E.fr.mul(t, beta, evalSigma2[i]);
                E.fr.add(e3b, bb, t);
                E.fr.add(e3b, e3b, gamma);

                E.fr.mul(t, beta, evalSigma3[i]);
                E.fr.add(e3c, c, t);
                E.fr.add(e3c, e3c, gamma);

                mulZ.mul4(e3, e3z, e3a, e3b, e3c, zw, ap, bp, cp, zWp, p);
                E.fr.mul(e3, e3, alpha);
                E.fr.mul(e3z, e3z, alpha);

                // e4 := alpha^2 (z(X) - 1) L1(X)
                FrElement e4, e4z;
                E.fr.sub(e4, z, one);
                E.fr.mul(e4, e4, evalL1[i]);
                E.fr.mul(e4, e4, alpha2);

                E.fr.mul(e4z, zp, evalL1[i]);
                E.fr.mul(e4z, e4z, alpha2);

                E.fr.add(t, e1, e2);
                E.fr.sub(t, t, e3);
                E.fr.add(polT[i], t, e4);

                E.fr.add(t, e1z, e2z);
                E.fr.sub(t, t, e3z);
                E.fr.add(polTz[i], t, e4z);
            }
        });
    }

    // Nothing below reads the values on the extended domain.
    Poly().swap(evalA);
    Poly().swap(evalB);
    Poly().swap(evalC);
    Poly().swap(evalZ);

    fft->ifft(polT.data(), n4);

    // PI(X) is minus the public values on their Lagrange polynomials: the
    // polynomial of degree below n that is -a(w^j) at the j-th point of the
    // domain for each public signal, and zero at the others. snarkjs adds it
    // point by point from the Lagrange polynomials of the key, at a cost that
    // grows with the number of public signals. Its coefficients, added here,
    // give the same polynomial.
    if (nPublic > 0) {
        Poly polPI(n, zero);
        for (u_int32_t j = 0; j < nPublic; j++) {
            E.fr.neg(polPI[j], bufA[j]);
        }
        fft->ifft(polPI.data(), n);
        Polynomial::add(E, polT, polPI.data(), n);
    }

    // An invalid witness shows here: the numerator is not a multiple of Z_H.
    Polynomial::divZh(E, polT, n, 4);

    fft->ifft(polTz.data(), n4);
    Polynomial::add(E, polT, polTz.data(), n4);
    Poly().swap(polTz);

    if (Polynomial::degree(E, polT) >= 3 * n + 6) {
        throw std::runtime_error("T Polynomial is not well calculated");
    }

    // t(X) is split in three, T1 and T2 of n coefficients and T3 of n + 6,
    // and b10 and b11 blind the parts without changing their sum:
    //   T1(X) = T1'(X) + b10 X^n
    //   T2(X) = T2'(X) - b10 + b11 X^n
    //   T3(X) = T3'(X) - b11
    Poly polT1(polT.begin(), polT.begin() + n);
    Poly polT2(polT.begin() + n, polT.begin() + 2 * n);
    Poly polT3(polT.begin() + 2 * n, polT.begin() + 3 * n + 6);

    Poly().swap(polT);

    polT1.push_back(b[10]);
    E.fr.sub(polT2[0], polT2[0], b[10]);
    polT2.push_back(b[11]);
    E.fr.sub(polT3[0], polT3[0], b[11]);

    // STEP 3.3 - [T1]_1, [T2]_1, [T3]_1
    Polynomial::commit(E, proof->T1, polT1, ptau);
    Polynomial::commit(E, proof->T2, polT2, ptau);
    Polynomial::commit(E, proof->T3, polT3, ptau);

    ///////////////
    // ROUND 4
    ///////////////

    // STEP 4.1 - Evaluation challenge xi
    FrElement xi, xiw;

    transcript.reset();
    transcript.addScalar(alpha);
    transcript.addPolCommitment(proof->T1);
    transcript.addPolCommitment(proof->T2);
    transcript.addPolCommitment(proof->T3);
    transcript.getChallenge(xi);
    E.fr.mul(xiw, xi, omega);

    // STEP 4.2 - a(xi), b(xi), c(xi), s1(xi), s2(xi), z(xi omega)
    Polynomial::evaluate(E, proof->eval_a, polA.data(), polA.size(), xi);
    Polynomial::evaluate(E, proof->eval_b, polB.data(), polB.size(), xi);
    Polynomial::evaluate(E, proof->eval_c, polC.data(), polC.size(), xi);
    Polynomial::evaluate(E, proof->eval_s1, polSigma1, n, xi);
    Polynomial::evaluate(E, proof->eval_s2, polSigma2, n, xi);
    Polynomial::evaluate(E, proof->eval_zw, polZ.data(), polZ.size(), xiw);

    ///////////////
    // ROUND 5
    ///////////////

    // STEP 5.1 - Opening challenge v
    FrElement v[6];

    transcript.reset();
    transcript.addScalar(xi);
    transcript.addScalar(proof->eval_a);
    transcript.addScalar(proof->eval_b);
    transcript.addScalar(proof->eval_c);
    transcript.addScalar(proof->eval_s1);
    transcript.addScalar(proof->eval_s2);
    transcript.addScalar(proof->eval_zw);
    transcript.getChallenge(v[1]);
    for (int i = 2; i < 6; i++) {
        E.fr.mul(v[i], v[i - 1], v[1]);
    }

    // STEP 5.2 - Linearisation polynomial r(X)
    Poly polR(n + 6, zero);
    {
        FrElement xin = xi;
        for (u_int32_t i = 0; i < power; i++) {
            E.fr.square(xin, xin);
        }

        FrElement zh;
        E.fr.sub(zh, xin, one);

        FrElement nFr;
        E.fr.set(nFr, (int)domainSize);

        // L_i(xi) = w^(i-1) Z_H(xi) / (n (xi - w^(i-1))), and PI(xi).
        FrElement eval_l1 = zero;
        FrElement eval_pi = zero;
        FrElement w = one;
        for (u_int32_t i = 0; i < (nPublic > 0 ? nPublic : 1); i++) {
            FrElement num, den, l, t;

            E.fr.mul(num, w, zh);
            E.fr.sub(den, xi, w);
            E.fr.mul(den, nFr, den);
            E.fr.div(l, num, den);

            if (i == 0) {
                eval_l1 = l;
            }
            if (i < nPublic) {
                FrElement pub;
                E.fr.toMontgomery(pub, getWitness(i + 1));
                E.fr.mul(t, pub, l);
                E.fr.sub(eval_pi, eval_pi, t);
            }
            E.fr.mul(w, w, omega);
        }

        FrElement t, coef_ab, betaxi, e2a, e2b, e2c, e2, e3a, e3b, e3, e4;

        E.fr.mul(coef_ab, proof->eval_a, proof->eval_b);

        E.fr.mul(betaxi, beta, xi);

        E.fr.add(e2a, proof->eval_a, betaxi);
        E.fr.add(e2a, e2a, gamma);

        E.fr.mul(t, betaxi, k1);
        E.fr.add(e2b, proof->eval_b, t);
        E.fr.add(e2b, e2b, gamma);

        E.fr.mul(t, betaxi, k2);
        E.fr.add(e2c, proof->eval_c, t);
        E.fr.add(e2c, e2c, gamma);

        E.fr.mul(e2, e2a, e2b);
        E.fr.mul(e2, e2, e2c);
        E.fr.mul(e2, e2, alpha);

        E.fr.mul(t, beta, proof->eval_s1);
        E.fr.add(e3a, proof->eval_a, t);
        E.fr.add(e3a, e3a, gamma);

        E.fr.mul(t, beta, proof->eval_s2);
        E.fr.add(e3b, proof->eval_b, t);
        E.fr.add(e3b, e3b, gamma);

        E.fr.mul(e3, e3a, e3b);
        E.fr.mul(e3, e3, proof->eval_zw);
        E.fr.mul(e3, e3, alpha);

        E.fr.mul(e4, eval_l1, alpha2);

        Polynomial::addScaled(E, polR, polQm, n, coef_ab);
        Polynomial::addScaled(E, polR, polQl, n, proof->eval_a);
        Polynomial::addScaled(E, polR, polQr, n, proof->eval_b);
        Polynomial::addScaled(E, polR, polQo, n, proof->eval_c);
        Polynomial::add(E, polR, polQc, n);
        Polynomial::addScaled(E, polR, polZ.data(), polZ.size(), e2);

        FrElement negE3Beta;
        E.fr.mul(negE3Beta, e3, beta);
        E.fr.neg(negE3Beta, negE3Beta);
        Polynomial::addScaled(E, polR, polSigma3, n, negE3Beta);

        Polynomial::addScaled(E, polR, polZ.data(), polZ.size(), e4);

        // Z_H(xi) (T1(X) + xi^n T2(X) + xi^2n T3(X))
        Poly tmp(polT3);
        FrElement xin2;
        E.fr.square(xin2, xin);
        Polynomial::mulScalar(E, tmp, xin2);
        Polynomial::addScaled(E, tmp, polT2.data(), polT2.size(), xin);
        Polynomial::add(E, tmp, polT1.data(), polT1.size());
        Polynomial::mulScalar(E, tmp, zh);

        Polynomial::sub(E, polR, tmp.data(), tmp.size());

        // r0 := PI(xi) - e3 (c(xi) + gamma) - e4
        FrElement r0;
        E.fr.add(t, proof->eval_c, gamma);
        E.fr.mul(t, e3, t);
        E.fr.sub(r0, eval_pi, t);
        E.fr.sub(r0, r0, e4);

        E.fr.add(polR[0], polR[0], r0);
    }

    // STEP 5.3 - Opening proof polynomial Wxi(X)
    Poly polWxi(polR);
    {
        FrElement t;

        Polynomial::addScaled(E, polWxi, polA.data(), polA.size(), v[1]);
        Polynomial::addScaled(E, polWxi, polB.data(), polB.size(), v[2]);
        Polynomial::addScaled(E, polWxi, polC.data(), polC.size(), v[3]);
        Polynomial::addScaled(E, polWxi, polSigma1, n, v[4]);
        Polynomial::addScaled(E, polWxi, polSigma2, n, v[5]);

        E.fr.mul(t, v[1], proof->eval_a);
        E.fr.sub(polWxi[0], polWxi[0], t);
        E.fr.mul(t, v[2], proof->eval_b);
        E.fr.sub(polWxi[0], polWxi[0], t);
        E.fr.mul(t, v[3], proof->eval_c);
        E.fr.sub(polWxi[0], polWxi[0], t);
        E.fr.mul(t, v[4], proof->eval_s1);
        E.fr.sub(polWxi[0], polWxi[0], t);
        E.fr.mul(t, v[5], proof->eval_s2);
        E.fr.sub(polWxi[0], polWxi[0], t);

        Polynomial::divByZerofier(E, polWxi, 1, xi);
    }

    // STEP 5.4 - Opening proof polynomial Wxiw(X)
    Poly polWxiw(polZ);
    E.fr.sub(polWxiw[0], polWxiw[0], proof->eval_zw);
    Polynomial::divByZerofier(E, polWxiw, 1, xiw);

    // STEP 5.5 - [Wxi]_1, [Wxiw]_1
    Polynomial::commit(E, proof->Wxi, polWxi, ptau);
    Polynomial::commit(E, proof->Wxiw, polWxiw, ptau);

    if (challenges) {
        challenges->beta = beta;
        challenges->gamma = gamma;
        challenges->alpha = alpha;
        challenges->xi = xi;
        challenges->v = v[1];
    }

    return proof;
}

} // namespace Plonk
