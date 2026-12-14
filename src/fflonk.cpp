#include <cstring>
#include <stdexcept>

#include "curve_utils.hpp"
#include "misc.hpp"
#include "polynomial.hpp"
#include "transcript.hpp"

// The prover follows snarkjs's fflonk_prove.js step by step, and names things
// as it does, so that the two can be read side by side. It implements
// https://eprint.iacr.org/2021/1167.pdf.

namespace Fflonk {

template <typename Engine>
nlohmann::ordered_json Proof<Engine>::toJson() {
    nlohmann::ordered_json polynomials;
    polynomials["C1"] = CurveUtils::g1ToJson(E, C1);
    polynomials["C2"] = CurveUtils::g1ToJson(E, C2);
    polynomials["W1"] = CurveUtils::g1ToJson(E, W1);
    polynomials["W2"] = CurveUtils::g1ToJson(E, W2);

    nlohmann::ordered_json evaluations;
    evaluations["ql"] = E.fr.toString(ql);
    evaluations["qr"] = E.fr.toString(qr);
    evaluations["qm"] = E.fr.toString(qm);
    evaluations["qo"] = E.fr.toString(qo);
    evaluations["qc"] = E.fr.toString(qc);
    evaluations["s1"] = E.fr.toString(s1);
    evaluations["s2"] = E.fr.toString(s2);
    evaluations["s3"] = E.fr.toString(s3);
    evaluations["a"] = E.fr.toString(a);
    evaluations["b"] = E.fr.toString(b);
    evaluations["c"] = E.fr.toString(c);
    evaluations["z"] = E.fr.toString(z);
    evaluations["zw"] = E.fr.toString(zw);
    evaluations["t1w"] = E.fr.toString(t1w);
    evaluations["t2w"] = E.fr.toString(t2w);
    evaluations["inv"] = E.fr.toString(inv);

    nlohmann::ordered_json p;
    p["polynomials"] = polynomials;
    p["evaluations"] = evaluations;
    p["protocol"] = "fflonk";
    p["curve"] = CurveUtils::CurveName<Engine>::name();

    return p;
}

// A 32-bit little-endian number at any alignment.
static inline u_int32_t readU32(const uint8_t *p) {
    return (u_int32_t)p[0] | ((u_int32_t)p[1] << 8) | ((u_int32_t)p[2] << 16) | ((u_int32_t)p[3] << 24);
}

template <typename Engine>
Prover<Engine>::Prover(Engine &_E, ZKeyUtils::FflonkHeader &header, BinFileUtils::BinFile &zkey) :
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

    // The loops of the thread pool count with an int, up to 9 * domainSize.
    if (domainSize > ((u_int32_t)1 << 27)) {
        throw std::invalid_argument("The circuit is too large: its domain has more than 2^27 points");
    }

    while (((u_int64_t)1 << power) < domainSize) {
        power++;
    }

    memcpy((void *)&k1, header.k1, sizeof(FrElement));
    memcpy((void *)&k2, header.k2, sizeof(FrElement));
    memcpy((void *)&w3, header.w3, sizeof(FrElement));
    memcpy((void *)&w4, header.w4, sizeof(FrElement));
    memcpy((void *)&w8, header.w8, sizeof(FrElement));
    memcpy((void *)&wr, header.wr, sizeof(FrElement));

    commitC0 = (G1PointAffine *)header.C0;

    additions = (const uint8_t *)zkey.getSectionData(ZKeyUtils::FFLONK_ADDITIONS_SECTION);
    mapA = (const uint8_t *)zkey.getSectionData(ZKeyUtils::FFLONK_A_MAP_SECTION);
    mapB = (const uint8_t *)zkey.getSectionData(ZKeyUtils::FFLONK_B_MAP_SECTION);
    mapC = (const uint8_t *)zkey.getSectionData(ZKeyUtils::FFLONK_C_MAP_SECTION);

    polQl = (FrElement *)zkey.getSectionData(ZKeyUtils::FFLONK_QL_SECTION);
    polQr = (FrElement *)zkey.getSectionData(ZKeyUtils::FFLONK_QR_SECTION);
    polQm = (FrElement *)zkey.getSectionData(ZKeyUtils::FFLONK_QM_SECTION);
    polQo = (FrElement *)zkey.getSectionData(ZKeyUtils::FFLONK_QO_SECTION);
    polQc = (FrElement *)zkey.getSectionData(ZKeyUtils::FFLONK_QC_SECTION);
    polSigma1 = (FrElement *)zkey.getSectionData(ZKeyUtils::FFLONK_SIGMA1_SECTION);
    polSigma2 = (FrElement *)zkey.getSectionData(ZKeyUtils::FFLONK_SIGMA2_SECTION);
    polSigma3 = (FrElement *)zkey.getSectionData(ZKeyUtils::FFLONK_SIGMA3_SECTION);
    polLagrange = (FrElement *)zkey.getSectionData(ZKeyUtils::FFLONK_LAGRANGE_SECTION);
    polC0 = (FrElement *)zkey.getSectionData(ZKeyUtils::FFLONK_C0_SECTION);
    ptau = (G1PointAffine *)zkey.getSectionData(ZKeyUtils::FFLONK_PTAU_SECTION);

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
    const u_int64_t n2 = 2 * n;
    const u_int64_t n4 = 4 * n;
    const u_int32_t nWitness = nVars - nAdditions;
    const FrElement zero = E.fr.zero();
    const FrElement one = E.fr.one();

    // Fr.w[power] in snarkjs: the generator of the domain.
    const FrElement omega = fft->root(power, 1);

    // The polynomials of the zkey: coefficients, then values on the extended domain.
    const FrElement *evalQl = polQl + n;
    const FrElement *evalQr = polQr + n;
    const FrElement *evalQm = polQm + n;
    const FrElement *evalQo = polQo + n;
    const FrElement *evalQc = polQc + n;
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

    // The first witness element is not used in FFLONK. snarkjs sets it to zero.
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

    // STEP 1.1 - Blinding scalars (b1, ..., b9)
    FrElement b[10];
    for (int i = 1; i <= 9; i++) {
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

    // The last two points of the domain hold no constraint: the blinding
    // scalars b1 to b6 go there. snarkjs takes them as it takes the witness,
    // as numbers to put in Montgomery form.
    E.fr.toMontgomery(bufA[n - 2], b[1]);
    E.fr.toMontgomery(bufA[n - 1], b[2]);
    E.fr.toMontgomery(bufB[n - 2], b[3]);
    E.fr.toMontgomery(bufB[n - 1], b[4]);
    E.fr.toMontgomery(bufC[n - 2], b[5]);
    E.fr.toMontgomery(bufC[n - 1], b[6]);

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

    // STEP 1.3 - Quotient polynomial T0(X)
    //   T0(X) = [qL(X)a(X) + qR(X)b(X) + qM(X)a(X)b(X) + qO(X)c(X) + qC(X) + PI(X)] / Z_H(X)
    Poly polT0(n4);

    threadPool.parallelFor(0, n4, [&] (int64_t begin, int64_t end, uint64_t idThread) {
        for (int64_t i = begin; i < end; i++) {
            const FrElement &a = evalA[i];
            const FrElement &bb = evalB[i];
            const FrElement &c = evalC[i];
            FrElement t, t0;

            E.fr.mul(t0, a, evalQl[i]);

            E.fr.mul(t, bb, evalQr[i]);
            E.fr.add(t0, t0, t);

            E.fr.mul(t, a, bb);
            E.fr.mul(t, t, evalQm[i]);
            E.fr.add(t0, t0, t);

            E.fr.mul(t, c, evalQo[i]);
            E.fr.add(t0, t0, t);

            // PI(X) is added below, to the coefficients.
            E.fr.add(polT0[i], t0, evalQc[i]);
        }
    });

    fft->ifft(polT0.data(), n4);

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
        Polynomial::add(E, polT0, polPI.data(), n);
    }

    // An invalid witness shows here: the numerator is not a multiple of Z_H.
    Polynomial::divByZerofier(E, polT0, n, one);

    if (Polynomial::degree(E, polT0) >= 2 * n - 2) {
        throw std::runtime_error("T0 Polynomial is not well calculated");
    }

    // STEP 1.4 - The combined polynomial C1(X) = a(X^4) + X b(X^4) + X^2 c(X^4) + X^3 T0(X^4)
    Poly polC1(8 * n, zero);
    Polynomial::interleave(E, polC1, 4, 0, polA.data(), n);
    Polynomial::interleave(E, polC1, 4, 1, polB.data(), n);
    Polynomial::interleave(E, polC1, 4, 2, polC.data(), n);
    Polynomial::interleave(E, polC1, 4, 3, polT0.data(), 2 * n);
    Poly().swap(polT0);

    // STEP 1.5 - [C1]_1
    Polynomial::commit(E, proof->C1, polC1, ptau);

    ///////////////
    // ROUND 2
    ///////////////

    // STEP 2.1 - Permutation challenges beta and gamma
    FrElement beta, gamma;

    transcript.reset();
    transcript.addPolCommitment(*commitC0);
    for (u_int32_t i = 0; i < nPublic; i++) {
        transcript.addScalar(bufA[i]);
    }
    transcript.addPolCommitment(proof->C1);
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

    // b7, b8 and b9 blind z(X). snarkjs takes their limbs as elements in
    // Montgomery form.
    Polynomial::blind(E, polZ, Poly({ b[9], b[8], b[7] }));

    // STEP 2.3 - Quotient polynomials T1(X) and T2(X). Each is computed as
    // T + Tz: the part without the blinding of z(X), divided by Z_H, and the
    // part the blinding adds, which is a multiple of Z_H already.
    //
    //   T1(X) = (z(X) - 1) L1(X) / Z_H(X), over 2n points
    Poly polT1(n2);
    {
        Poly polT1z(n2);

        threadPool.parallelFor(0, n2, [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t i = begin; i < end; i++) {
                const FrElement &w = fft->root(power + 1, i);
                const FrElement &l1 = evalL1[i * 2];
                FrElement w2, zp, t;

                E.fr.square(w2, w);
                E.fr.mul(zp, b[7], w2);
                E.fr.mul(t, b[8], w);
                E.fr.add(zp, zp, t);
                E.fr.add(zp, zp, b[9]);

                E.fr.sub(t, evalZ[i * 2], one);
                E.fr.mul(polT1[i], t, l1);
                E.fr.mul(polT1z[i], zp, l1);
            }
        });

        fft->ifft(polT1.data(), n2);
        Polynomial::divByZerofier(E, polT1, n, one);

        fft->ifft(polT1z.data(), n2);
        Polynomial::add(E, polT1, polT1z.data(), n2);
    }

    if (Polynomial::degree(E, polT1) >= n + 2) {
        throw std::runtime_error("T1 Polynomial is not well calculated");
    }

    //   T2(X) = [(a(X) + beta X + gamma)(b(X) + beta k1 X + gamma)(c(X) + beta k2 X + gamma) z(X)
    //            - (a(X) + beta s1(X) + gamma)(b(X) + beta s2(X) + gamma)(c(X) + beta s3(X) + gamma) z(X w)] / Z_H(X)
    Poly polT2(n4);
    {
        Poly polT2z(n4);

        threadPool.parallelFor(0, n4, [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t i = begin; i < end; i++) {
                const FrElement &w = fft->root(power + 2, i);
                const FrElement &a = evalA[i];
                const FrElement &bb = evalB[i];
                const FrElement &c = evalC[i];
                const FrElement &z = evalZ[i];
                const FrElement &zW = evalZ[(i + 4) % n4];

                FrElement t, w2, wW, wW2, zp, zWp;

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

                FrElement betaX, e11, e12, e13, e1, e1z;
                E.fr.mul(betaX, beta, w);

                E.fr.add(e11, a, betaX);
                E.fr.add(e11, e11, gamma);

                E.fr.mul(t, betaX, k1);
                E.fr.add(e12, bb, t);
                E.fr.add(e12, e12, gamma);

                E.fr.mul(t, betaX, k2);
                E.fr.add(e13, c, t);
                E.fr.add(e13, e13, gamma);

                E.fr.mul(t, e11, e12);
                E.fr.mul(t, t, e13);
                E.fr.mul(e1, t, z);
                E.fr.mul(e1z, t, zp);

                FrElement e21, e22, e23, e2, e2z;

                E.fr.mul(t, beta, evalSigma1[i]);
                E.fr.add(e21, a, t);
                E.fr.add(e21, e21, gamma);

                E.fr.mul(t, beta, evalSigma2[i]);
                E.fr.add(e22, bb, t);
                E.fr.add(e22, e22, gamma);

                E.fr.mul(t, beta, evalSigma3[i]);
                E.fr.add(e23, c, t);
                E.fr.add(e23, e23, gamma);

                E.fr.mul(t, e21, e22);
                E.fr.mul(t, t, e23);
                E.fr.mul(e2, t, zW);
                E.fr.mul(e2z, t, zWp);

                E.fr.sub(polT2[i], e1, e2);
                E.fr.sub(polT2z[i], e1z, e2z);
            }
        });

        // Nothing below reads the values on the extended domain.
        Poly().swap(evalA);
        Poly().swap(evalB);
        Poly().swap(evalC);
        Poly().swap(evalZ);

        fft->ifft(polT2.data(), n4);
        Polynomial::divByZerofier(E, polT2, n, one);

        fft->ifft(polT2z.data(), n4);
        Polynomial::add(E, polT2, polT2z.data(), n4);
    }

    if (Polynomial::degree(E, polT2) >= 3 * n) {
        throw std::runtime_error("T2 Polynomial is not well calculated");
    }

    // STEP 2.4 - The combined polynomial C2(X) = z(X^3) + X T1(X^3) + X^2 T2(X^3)
    Poly polC2(9 * n, zero);
    Polynomial::interleave(E, polC2, 3, 0, polZ.data(), polZ.size());
    Polynomial::interleave(E, polC2, 3, 1, polT1.data(), n + 2);
    Polynomial::interleave(E, polC2, 3, 2, polT2.data(), 3 * n);

    // STEP 2.5 - [C2]_1
    Polynomial::commit(E, proof->C2, polC2, ptau);

    ///////////////
    // ROUND 3
    ///////////////

    // STEP 3.1 - Evaluation challenge xi. The transcript gives a seed, and
    // xi = seed^24, so that xi has the roots the opening needs:
    //   h0 = seed^3, with h0^8 = xi
    //   h1 = seed^6, with h1^4 = xi
    //   h2 = seed^8, with h2^3 = xi
    //   h3 = h2 times a cube root of the generator, with h3^3 = xi w
    FrElement xiSeed, xiSeed2, xi, xiw;

    transcript.reset();
    transcript.addScalar(gamma);
    transcript.addPolCommitment(proof->C2);
    transcript.getChallenge(xiSeed);
    E.fr.square(xiSeed2, xiSeed);

    // S0: the 8 eighth roots of xi; S1: its 4 fourth roots; S2: its 3 cube
    // roots, then the 3 cube roots of xi w.
    Poly S0(8), S1(4), S2(6);

    E.fr.mul(S0[0], xiSeed2, xiSeed);
    for (int i = 1; i < 8; i++) {
        E.fr.mul(S0[i], S0[i - 1], w8);
    }

    E.fr.square(S1[0], S0[0]);
    for (int i = 1; i < 4; i++) {
        E.fr.mul(S1[i], S1[i - 1], w4);
    }

    E.fr.mul(S2[0], S1[0], xiSeed2);
    E.fr.mul(S2[1], S2[0], w3);
    E.fr.mul(S2[2], S2[1], w3);
    E.fr.mul(S2[3], S2[0], wr);
    E.fr.mul(S2[4], S2[3], w3);
    E.fr.mul(S2[5], S2[4], w3);

    E.fr.square(xi, S2[0]);
    E.fr.mul(xi, xi, S2[0]);
    E.fr.mul(xiw, xi, omega);

    // STEP 3.2 - Opening evaluations
    Polynomial::evaluate(E, proof->ql, polQl, n, xi);
    Polynomial::evaluate(E, proof->qr, polQr, n, xi);
    Polynomial::evaluate(E, proof->qm, polQm, n, xi);
    Polynomial::evaluate(E, proof->qo, polQo, n, xi);
    Polynomial::evaluate(E, proof->qc, polQc, n, xi);
    Polynomial::evaluate(E, proof->s1, polSigma1, n, xi);
    Polynomial::evaluate(E, proof->s2, polSigma2, n, xi);
    Polynomial::evaluate(E, proof->s3, polSigma3, n, xi);
    Polynomial::evaluate(E, proof->a, polA.data(), polA.size(), xi);
    Polynomial::evaluate(E, proof->b, polB.data(), polB.size(), xi);
    Polynomial::evaluate(E, proof->c, polC.data(), polC.size(), xi);
    Polynomial::evaluate(E, proof->z, polZ.data(), polZ.size(), xi);
    Polynomial::evaluate(E, proof->zw, polZ.data(), polZ.size(), xiw);
    Polynomial::evaluate(E, proof->t1w, polT1.data(), polT1.size(), xiw);
    Polynomial::evaluate(E, proof->t2w, polT2.data(), polT2.size(), xiw);

    Poly().swap(polA);
    Poly().swap(polB);
    Poly().swap(polC);
    Poly().swap(polZ);
    Poly().swap(polT1);
    Poly().swap(polT2);

    ///////////////
    // ROUND 4
    ///////////////

    // STEP 4.1 - Challenge alpha
    FrElement alpha, alpha2;

    transcript.reset();
    transcript.addScalar(xiSeed);
    transcript.addScalar(proof->ql);
    transcript.addScalar(proof->qr);
    transcript.addScalar(proof->qm);
    transcript.addScalar(proof->qo);
    transcript.addScalar(proof->qc);
    transcript.addScalar(proof->s1);
    transcript.addScalar(proof->s2);
    transcript.addScalar(proof->s3);
    transcript.addScalar(proof->a);
    transcript.addScalar(proof->b);
    transcript.addScalar(proof->c);
    transcript.addScalar(proof->z);
    transcript.addScalar(proof->zw);
    transcript.addScalar(proof->t1w);
    transcript.addScalar(proof->t2w);
    transcript.getChallenge(alpha);
    E.fr.square(alpha2, alpha);

    // STEP 4.2 - The polynomials R0, R1 and R2 that agree with C0, C1 and C2
    // on S0, S1 and S2
    auto interpolateOn = [&] (const Poly &points, const FrElement *pol, u_int64_t size) {
        Poly values(points.size());
        for (size_t i = 0; i < points.size(); i++) {
            Polynomial::evaluate(E, values[i], pol, size, points[i]);
        }
        return Polynomial::interpolate(E, points, values);
    };

    const Poly polR0 = interpolateOn(S0, polC0, 8 * n);
    const Poly polR1 = interpolateOn(S1, polC1.data(), polC1.size());
    const Poly polR2 = interpolateOn(S2, polC2.data(), polC2.size());

    // STEP 4.3 - F(X) = (C0(X) - R0(X)) / (X^8 - xi)
    //                 + alpha (C1(X) - R1(X)) / (X^4 - xi)
    //                 + alpha^2 (C2(X) - R2(X)) / ((X^3 - xi)(X^3 - xi w))
    Poly polF(polC0, polC0 + 8 * n);
    Polynomial::sub(E, polF, polR0.data(), polR0.size());
    Polynomial::divByZerofier(E, polF, 8, xi);
    {
        Poly f2(polC1);
        Polynomial::sub(E, f2, polR1.data(), polR1.size());
        Polynomial::mulScalar(E, f2, alpha);
        Polynomial::divByZerofier(E, f2, 4, xi);
        Polynomial::add(E, polF, f2.data(), f2.size());
    }
    {
        Poly f3(polC2);
        Polynomial::sub(E, f3, polR2.data(), polR2.size());
        Polynomial::mulScalar(E, f3, alpha2);
        Polynomial::divByZerofier(E, f3, 3, xi);
        Polynomial::divByZerofier(E, f3, 3, xiw);
        Polynomial::add(E, polF, f3.data(), f3.size());
    }

    if (Polynomial::degree(E, polF) >= 9 * n - 6) {
        throw std::runtime_error("F Polynomial is not well calculated");
    }

    // STEP 4.4 - [W1]_1
    Polynomial::commit(E, proof->W1, polF, ptau);

    ///////////////
    // ROUND 5
    ///////////////

    // STEP 5.1 - Evaluation point y
    FrElement y;

    transcript.reset();
    transcript.addScalar(alpha);
    transcript.addPolCommitment(proof->W1);
    transcript.getChallenge(y);

    // STEP 5.2 - L(X) = preL0 (C0(X) - R0(y)) + preL1 (C1(X) - R1(y)) + preL2 (C2(X) - R2(y)) - ZT(y) F(X)
    // where mulL0, mulL1 and mulL2 are the zerofiers of S0, S1 and S2 at y,
    // and ZT that of the three sets.
    FrElement evalR0Y, evalR1Y, evalR2Y;
    Polynomial::evaluate(E, evalR0Y, polR0.data(), polR0.size(), y);
    Polynomial::evaluate(E, evalR1Y, polR1.data(), polR1.size(), y);
    Polynomial::evaluate(E, evalR2Y, polR2.data(), polR2.size(), y);

    auto zerofierAt = [&] (const Poly &points) {
        FrElement product = one;
        for (const FrElement &point : points) {
            FrElement t;
            E.fr.sub(t, y, point);
            E.fr.mul(product, product, t);
        }
        return product;
    };

    const FrElement mulL0 = zerofierAt(S0);
    const FrElement mulL1 = zerofierAt(S1);
    const FrElement mulL2 = zerofierAt(S2);

    FrElement preL0, preL1, preL2, evalZTY, evalZTS2Y;
    E.fr.mul(preL0, mulL1, mulL2);
    E.fr.mul(preL1, mulL0, mulL2);
    E.fr.mul(preL1, alpha, preL1);
    E.fr.mul(preL2, mulL0, mulL1);
    E.fr.mul(preL2, alpha2, preL2);
    E.fr.mul(evalZTS2Y, mulL1, mulL2);
    E.fr.mul(evalZTY, mulL0, evalZTS2Y);

    Poly polL(9 * n, zero);
    Polynomial::addScaled(E, polL, polC0, 8 * n, preL0);
    Polynomial::addScaled(E, polL, polC1.data(), polC1.size(), preL1);
    Polynomial::addScaled(E, polL, polC2.data(), polC2.size(), preL2);
    {
        FrElement t, constant;
        E.fr.mul(constant, preL0, evalR0Y);
        E.fr.mul(t, preL1, evalR1Y);
        E.fr.add(constant, constant, t);
        E.fr.mul(t, preL2, evalR2Y);
        E.fr.add(constant, constant, t);
        E.fr.sub(polL[0], polL[0], constant);

        FrElement negEvalZTY;
        E.fr.neg(negEvalZTY, evalZTY);
        Polynomial::addScaled(E, polL, polF.data(), polF.size(), negEvalZTY);
    }
    Poly().swap(polC1);
    Poly().swap(polC2);
    Poly().swap(polF);

    // STEP 5.3 - W'(X) = L(X) / (ZTS2(y) (X - y)), with ZTS2 the zerofier of S1 and S2
    {
        FrElement invZTS2Y;
        E.fr.inv(invZTS2Y, evalZTS2Y);
        Polynomial::mulScalar(E, polL, invZTS2Y);
    }
    Polynomial::divByZerofier(E, polL, 1, y);

    if (Polynomial::degree(E, polL) >= 9 * n - 1) {
        throw std::runtime_error("Degree of L(X)/(ZTS2(y)(X-y)) is not correct");
    }

    // STEP 5.4 - [W2]_1
    Polynomial::commit(E, proof->W2, polL, ptau);

    // STEP 5.5 - The inverse of the product of every denominator the verifier
    // needs: the verifier checks it with one multiplication and takes each
    // inverse from it, in place of inverting them one by one.
    {
        FrElement product, t, den1;

        // Z_H(xi)
        FrElement xin = xi;
        for (u_int32_t i = 0; i < power; i++) {
            E.fr.square(xin, xin);
        }
        E.fr.sub(product, xin, one);

        // The zerofiers of S1 and S2 at y
        E.fr.mul(product, product, mulL1);
        E.fr.mul(product, product, mulL2);

        // The denominators of the Lagrange polynomials of S0: 8 h0^6 h0w8[7i mod 8] (y - h0w8[i])
        E.fr.square(den1, S0[0]);
        E.fr.mul(t, den1, S0[0]);
        E.fr.square(den1, t);
        E.fr.mul(den1, den1, E.fr.set(8));
        for (int i = 0; i < 8; i++) {
            E.fr.sub(t, y, S0[i]);
            E.fr.mul(t, t, S0[(7 * i) % 8]);
            E.fr.mul(t, t, den1);
            E.fr.mul(product, product, t);
        }

        // Of S1: 4 h1^2 h1w4[3i mod 4] (y - h1w4[i])
        E.fr.square(den1, S1[0]);
        E.fr.mul(den1, den1, E.fr.set(4));
        for (int i = 0; i < 4; i++) {
            E.fr.sub(t, y, S1[i]);
            E.fr.mul(t, t, S1[(3 * i) % 4]);
            E.fr.mul(t, t, den1);
            E.fr.mul(product, product, t);
        }

        // Of S2: 3 h2 (xi - xi w) h2w3[2i mod 3] (y - h2w3[i]),
        // and 3 h3 (xi w - xi) h3w3[2i mod 3] (y - h3w3[i])
        FrElement xiSubXiw, xiwSubXi;
        E.fr.sub(xiSubXiw, xi, xiw);
        E.fr.sub(xiwSubXi, xiw, xi);

        E.fr.mul(den1, S2[0], E.fr.set(3));
        E.fr.mul(den1, den1, xiSubXiw);
        for (int i = 0; i < 3; i++) {
            E.fr.sub(t, y, S2[i]);
            E.fr.mul(t, t, S2[(2 * i) % 3]);
            E.fr.mul(t, t, den1);
            E.fr.mul(product, product, t);
        }

        E.fr.mul(den1, S2[3], E.fr.set(3));
        E.fr.mul(den1, den1, xiwSubXi);
        for (int i = 0; i < 3; i++) {
            E.fr.sub(t, y, S2[3 + i]);
            E.fr.mul(t, t, S2[3 + (2 * i) % 3]);
            E.fr.mul(t, t, den1);
            E.fr.mul(product, product, t);
        }

        // Of the Lagrange polynomials of the public signals at xi, L1 at
        // least: n (xi - w^i)
        FrElement nFr, w = one;
        E.fr.set(nFr, (int)domainSize);
        for (u_int32_t i = 0; i < (nPublic > 0 ? nPublic : 1); i++) {
            E.fr.sub(t, xi, w);
            E.fr.mul(t, t, nFr);
            E.fr.mul(product, product, t);
            E.fr.mul(w, w, omega);
        }

        E.fr.inv(proof->inv, product);
    }

    if (challenges) {
        challenges->beta = beta;
        challenges->gamma = gamma;
        challenges->xiSeed = xiSeed;
        challenges->alpha = alpha;
        challenges->y = y;
    }

    return proof;
}

} // namespace Fflonk
