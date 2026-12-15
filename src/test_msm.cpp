// Correctness and benchmark harness for the multiexponentiations and the
// transforms of the Groth16 prover, on every curve in the build.
//
// Correctness:
//  - multiMulByScalarMSM against the older, independent ParallelMultiexp
//    implementation (multiMulByScalar), on scalar distributions that mimic
//    circom witnesses (mostly 0/1 and small values) plus boundary cases
//    around the 64-bit partition threshold and the top of the field;
//  - the four multiexponentiations over the witness as the prover runs them
//    (Groth16::witnessMSMs), in one batch and one after another, against the
//    same reference;
//  - the tables that the provers of a domain size share
//    (Groth16::DomainTables): their values, the h pipeline that reads them
//    against the classic ifft -> shift -> fft, and the registry that hands
//    them out.
//
// Usage: test_msm [bench]

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <chrono>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <algorithm>

#ifndef RAPIDSNARK_NO_BN254
#include "alt_bn128.hpp"
#endif
#ifndef RAPIDSNARK_NO_BLS12_381
#include "bls12_381.hpp"
#endif
#include "fft.hpp"
#include "groth16.hpp"

namespace {

std::mt19937_64 rng(0xC0FFEEULL);

int failures = 0;

void report(bool ok, const char *format, ...)
{
    va_list args;

    printf(ok ? "ok   " : "FAIL ");
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    printf("\n");

    if (!ok) {
        failures++;
    }
}

// Distinct affine points: pool[i] = (i+1)*G, tiled over the output array.
template <typename CurveT, typename PointAffineT>
void fillBases(CurveT &C, PointAffineT *bases, int n, int poolSize)
{
    std::vector<PointAffineT> pool(poolSize);

    C.copy(pool[0], C.oneAffine());
    for (int i = 1; i < poolSize; i++) {
        typename CurveT::Point t;
        C.add(t, pool[i-1], C.oneAffine());
        C.copy(pool[i], t);
    }
    for (int i = 0; i < n; i++) {
        bases[i] = pool[i % poolSize];
    }
}

enum Dist { DIST_RAND254, DIST_WITNESS, DIST_IDEN3, DIST_BINARY, DIST_U64, DIST_ZEROS, DIST_ONES, DIST_TOP };

const char *distName(Dist d)
{
    switch (d) {
    case DIST_RAND254: return "rand254";
    case DIST_WITNESS: return "witness";
    case DIST_IDEN3:   return "iden3";
    case DIST_BINARY:  return "binary";
    case DIST_U64:     return "u64";
    case DIST_ZEROS:   return "zeros";
    case DIST_ONES:    return "ones";
    case DIST_TOP:     return "top";
    }
    return "?";
}

double medianMs(std::vector<double> &v)
{
    std::sort(v.begin(), v.end());
    return v[v.size()/2];
}

template <typename Engine>
class Suite {
    // A scalar is a plain integer below r, as the prover reads it from a
    // witness: 4 little-endian 64-bit limbs on both curves.
    typedef typename Engine::FrElement Scalar;
    typedef typename Engine::G1Point G1Point;
    typedef typename Engine::G1PointAffine G1PointAffine;
    typedef typename Engine::G2Point G2Point;
    typedef typename Engine::G2PointAffine G2PointAffine;
    typedef Groth16::DomainTables<Engine> Tables;

    static_assert(sizeof(Scalar) == 4 * sizeof(uint64_t), "the scalars are expected to have 4 limbs");

    Engine &E;
    const char *curve;

    static void setZero(Scalar &s) { s.v[0] = s.v[1] = s.v[2] = s.v[3] = 0; }

    static void setU64(Scalar &s, uint64_t v) { setZero(s); s.v[0] = v; }

    static void setRand254(Scalar &s)
    {
        s.v[0] = rng();
        s.v[1] = rng();
        s.v[2] = rng();
        s.v[3] = rng() & 0x1fffffffffffffffULL; // < 2^253 < r, on both curves
    }

    // r - v: the top of the field, where the highest bit of r is set.
    void setRMinus(Scalar &s, uint64_t v)
    {
        setU64(s, v);
        s = E.fr.neg(s);
    }

    void fillScalars(Scalar *scalars, int n, Dist d)
    {
        for (int i = 0; i < n; i++) {
            switch (d) {
            case DIST_RAND254:
                setRand254(scalars[i]);
                break;
            case DIST_WITNESS: {
                // bit-decomposition-heavy circuit: mostly 0/1, a tail of full-width
                uint64_t p = rng() % 100;
                if      (p < 30) setZero(scalars[i]);
                else if (p < 60) setU64(scalars[i], 1);
                else if (p < 75) setU64(scalars[i], rng() & 0xffff);
                else if (p < 85) setU64(scalars[i], rng());
                else             setRand254(scalars[i]);
                break;
            }
            case DIST_IDEN3: {
                // measured on the credentialAtomicQuery* witnesses: hash-heavy,
                // so most wires are uniform field elements
                uint64_t p = rng() % 100;
                if      (p < 15) setZero(scalars[i]);
                else if (p < 20) setU64(scalars[i], 1);
                else if (p < 21) setU64(scalars[i], rng());
                else             setRand254(scalars[i]);
                break;
            }
            case DIST_BINARY:
                setU64(scalars[i], rng() & 1);
                break;
            case DIST_U64:
                setU64(scalars[i], rng());
                break;
            case DIST_ZEROS:
                setZero(scalars[i]);
                break;
            case DIST_ONES:
                setU64(scalars[i], 1);
                break;
            case DIST_TOP:
                // negative numbers, as circuits have them: r minus a small
                // value, and r minus a full-width one
                if (rng() & 1) {
                    setRMinus(scalars[i], (rng() & 0xffff) + 1);
                } else {
                    setRand254(scalars[i]);
                    scalars[i] = E.fr.neg(scalars[i]);
                }
                break;
            }
        }
    }

    template <typename CurveT>
    void check(CurveT &G, const char *group, const char *name,
               typename CurveT::PointAffine *bases, Scalar *scalars, int n)
    {
        typename CurveT::Point res, ref;

        G.multiMulByScalarMSM(res, bases, (uint8_t *)scalars, sizeof(Scalar), n);
        G.multiMulByScalar(ref, bases, (uint8_t *)scalars, sizeof(Scalar), n);

        report(G.eq(res, ref), "%s %s %-16s n=%d", curve, group, name, n);
    }

    // The sum the older implementation gives, which shares no code with the MSM.
    template <typename CurveT>
    void reference(CurveT &G, typename CurveT::Point &r,
                   typename CurveT::PointAffine *bases, Scalar *scalars, uint64_t n)
    {
        if (n == 0) {
            G.copy(r, G.zeroAffine());
        } else if (n == 1) {
            G.mulByScalar(r, bases[0], (uint8_t *)scalars, sizeof(Scalar));
        } else {
            G.multiMulByScalar(r, bases, (uint8_t *)scalars, sizeof(Scalar), n);
        }
    }

    // The witness phase of a proof, through the function prove() calls: in
    // one batch and one multiexponentiation after another. pointsC starts at
    // the first value that is not public.
    void checkWitnessMSMs(const char *name,
                          G1PointAffine *pointsA, G1PointAffine *pointsB1,
                          G2PointAffine *pointsB2, G1PointAffine *pointsC,
                          Scalar *scalars, u_int32_t nVars, u_int32_t nPublic)
    {
        G1Point refA, refB1, refC;
        G2Point refB2;

        reference(E.g1, refA, pointsA, scalars, nVars);
        reference(E.g1, refB1, pointsB1, scalars, nVars);
        reference(E.g2, refB2, pointsB2, scalars, nVars);
        reference(E.g1, refC, pointsC, scalars + nPublic + 1, nVars - nPublic - 1);

        for (int batched = 0; batched < 2; batched++) {
            G1Point a, b1, c;
            G2Point b2;

            Groth16::witnessMSMs(E, pointsA, pointsB1, pointsB2, pointsC, scalars,
                                 nVars, nPublic, batched != 0, a, b1, b2, c);

            std::string wrong;
            if (!E.g1.eq(a, refA))   wrong += " A";
            if (!E.g1.eq(b1, refB1)) wrong += " B1";
            if (!E.g2.eq(b2, refB2)) wrong += " B2";
            if (!E.g1.eq(c, refC))   wrong += " C";

            report(wrong.empty(), "%s witness MSMs %-10s %-8s nVars=%u nPublic=%u%s%s",
                   curve, batched ? "batched" : "sequential", name, nVars, nPublic,
                   wrong.empty() ? "" : ": wrong", wrong.c_str());
        }
    }

    bool sameTable(const Tables &a, const Tables &b)
    {
        if (a.domainSize != b.domainSize) {
            return false;
        }
        for (u_int32_t i = 0; i < a.domainSize; i++) {
            if (!E.fr.eq(a.cosetBR()[i], b.cosetBR()[i])) {
                return false;
            }
        }
        return true;
    }

public:
    Suite(Engine &_E, const char *_curve) : E(_E), curve(_curve) {}

    void correctness()
    {
        const int n = 8192;
        std::vector<G1PointAffine> bases(n);
        std::vector<Scalar> scalars(n);

        fillBases(E.g1, bases.data(), n, 1024);

        const Dist dists[] = { DIST_RAND254, DIST_WITNESS, DIST_IDEN3, DIST_BINARY,
                               DIST_U64, DIST_ZEROS, DIST_ONES, DIST_TOP };

        for (Dist d : dists) {
            fillScalars(scalars.data(), n, d);
            check(E.g1, "G1", distName(d), bases.data(), scalars.data(), n);
        }

        // Boundary values around the small/big partition threshold and the
        // top of the field, several of each so no class has a single element.
        {
            int i = 0;

            setU64(scalars[i++], 0);
            setU64(scalars[i++], 1);
            setU64(scalars[i++], 2);
            setU64(scalars[i++], 3);
            setU64(scalars[i++], 0x7fffffffffffffffULL);      // 2^63-1
            setU64(scalars[i++], 0x8000000000000000ULL);      // 2^63
            setU64(scalars[i++], 0xffffffffffffffffULL);      // 2^64-1 (max small)
            setZero(scalars[i]); scalars[i].v[1] = 1; i++;    // 2^64 (min big)
            setZero(scalars[i]); scalars[i].v[1] = 1; scalars[i].v[0] = 1; i++; // 2^64+1
            setZero(scalars[i]); scalars[i].v[3] = 0x2000000000000000ULL; i++;  // 2^253
            setRMinus(scalars[i++], 1);
            setRMinus(scalars[i++], 2);
            setU64(scalars[i++], 0xffffffffffffffffULL);
            setU64(scalars[i++], 1);
            setU64(scalars[i++], 0);
            setU64(scalars[i++], 0xffff);

            check(E.g1, "G1", "boundary", bases.data(), scalars.data(), i);

            // very small n
            check(E.g1, "G1", "n2", bases.data(), scalars.data(), 2);
            check(E.g1, "G1", "n3", bases.data(), scalars.data(), 3);
        }

        // ~10% infinity bases (real zkeys contain them in pointsA/B)
        {
            std::vector<G1PointAffine> basesInf(bases);

            for (int i = 0; i < n; i += 10) {
                E.g1.copy(basesInf[i], E.g1.zeroAffine());
            }
            fillScalars(scalars.data(), n, DIST_IDEN3);
            check(E.g1, "G1", "infinity", basesInf.data(), scalars.data(), n);
            fillScalars(scalars.data(), n, DIST_RAND254);
            check(E.g1, "G1", "infinity254", basesInf.data(), scalars.data(), n);
        }

        // tiny base pool: many equal points land in the same bucket, forcing
        // the doubling/cancellation paths of the batch-affine accumulator
        {
            std::vector<G1PointAffine> basesDup(n);

            fillBases(E.g1, basesDup.data(), n, 4);
            fillScalars(scalars.data(), n, DIST_RAND254);
            check(E.g1, "G1", "dup4-rand", basesDup.data(), scalars.data(), n);
            fillScalars(scalars.data(), n, DIST_U64);
            check(E.g1, "G1", "dup4-u64", basesDup.data(), scalars.data(), n);
        }

        // n=1 against plain scalar mul
        {
            G1Point res, ref;
            setRand254(scalars[0]);
            E.g1.multiMulByScalarMSM(res, bases.data(), (uint8_t *)scalars.data(), sizeof(Scalar), 1);
            E.g1.mulByScalar(ref, bases[0], (uint8_t *)scalars.data(), sizeof(Scalar));
            report(E.g1.eq(res, ref), "%s G1 n1", curve);
        }

        // the highest scalar there is: (r-1)*P is -P, whatever computes it
        {
            G1Point res, ref;
            setRMinus(scalars[0], 1);
            E.g1.multiMulByScalarMSM(res, bases.data(), (uint8_t *)scalars.data(), sizeof(Scalar), 1);
            E.g1.neg(ref, bases[0]);
            report(E.g1.eq(res, ref), "%s G1 n1 r-1", curve);
        }

        // n=0
        {
            G1Point res;
            E.g1.multiMulByScalarMSM(res, bases.data(), (uint8_t *)scalars.data(), sizeof(Scalar), 0);
            report(E.g1.isZero(res), "%s G1 n0", curve);
        }

        // G2
        {
            const int n2 = 4096;
            std::vector<G2PointAffine> bases2(n2);
            std::vector<Scalar> scalars2(n2);

            fillBases(E.g2, bases2.data(), n2, 512);

            for (Dist d : dists) {
                fillScalars(scalars2.data(), n2, d);
                check(E.g2, "G2", distName(d), bases2.data(), scalars2.data(), n2);
            }
        }
    }

    // The prover's witness phase: A, B1 (G1, shared scalars), B2 (G2, shared
    // scalars), C (G1, scalar suffix), checked against independent single
    // multiexponentiations. Both schedules run here whatever the machine:
    // prove() picks one from the number of threads.
    void batchCorrectness()
    {
        const u_int32_t n = 8192;
        const u_int32_t nPublic = 100;

        std::vector<G1PointAffine> basesA(n), basesB1(n), basesC(n - nPublic - 1);
        std::vector<G2PointAffine> basesB2(n);
        std::vector<Scalar> scalars(n);

        fillBases(E.g1, basesA.data(), n, 512);
        fillBases(E.g1, basesB1.data(), n, 300);
        fillBases(E.g1, basesC.data(), n - nPublic - 1, 700);
        fillBases(E.g2, basesB2.data(), n, 256);

        // As in a real zkey: the point of a wire that a polynomial does not
        // use is the point at infinity.
        for (u_int32_t i = 0; i < n; i += 7) {
            E.g1.copy(basesA[i], E.g1.zeroAffine());
        }
        for (u_int32_t i = 3; i < n; i += 5) {
            E.g1.copy(basesB1[i], E.g1.zeroAffine());
            E.g2.copy(basesB2[i], E.g2.zeroAffine());
        }

        const Dist dists[] = { DIST_IDEN3, DIST_WITNESS, DIST_BINARY, DIST_RAND254,
                               DIST_TOP, DIST_ZEROS, DIST_ONES };

        for (Dist d : dists) {
            fillScalars(scalars.data(), n, d);
            checkWitnessMSMs(distName(d), basesA.data(), basesB1.data(), basesB2.data(), basesC.data(),
                             scalars.data(), n, nPublic);
        }

        // The smallest circuits: nothing or one value left for C, and fewer
        // values than threads. The C points are those of the larger circuit,
        // which is as good as any other set.
        const u_int32_t small[][2] = { {1, 0}, {2, 0}, {2, 1}, {3, 1}, {17, 3}, {100, 99} };

        fillScalars(scalars.data(), n, DIST_RAND254);
        for (const u_int32_t *s : small) {
            checkWitnessMSMs("small", basesA.data(), basesB1.data(), basesB2.data(), basesC.data(),
                             scalars.data(), s[0], s[1]);
        }
    }

    // The tables as the prover makes them. They must hold omega_2n^BR(i) / n,
    // and the permutation-free DIF -> bitrev-indexed coset shift -> DIT
    // pipeline that reads them must produce exactly the ifft -> shift -> fft
    // coset evaluations the prover previously computed.
    void fftEquivalence()
    {
        for (u_int32_t n : { 1, 2, 4, 8, 1024 }) {
            Tables tables(E, n);

            // The table the prover kept before: of twice the domain, with
            // omega_2n among its roots.
            FFT<typename Engine::Fr> F(n*2);
            const u_int32_t pow = F.log2(n);

            bool ok = tables.domainSize == n;

            for (u_int32_t i = 0; i < n; i++) {
                Scalar expected;

                E.fr.mul(expected, F.root(pow+1, BR(i, pow)), F.nInv(pow));
                ok = ok && E.fr.eq(tables.cosetBR()[i], expected);
            }
            report(ok, "%s coset table n=%u", curve, n);

            std::vector<Scalar> x(n), y(n);

            for (u_int32_t i = 0; i < n; i++) {
                setRand254(x[i]);
                y[i] = x[i];
            }

            // classic path
            F.ifft(x.data(), n);
            for (u_int32_t i = 0; i < n; i++) {
                E.fr.mul(x[i], x[i], F.root(pow+1, i));
            }
            F.fft(x.data(), n);

            // permutation-free path, as in prove(): 1/n is in the table
            tables.fft().ifftDIFNatToRev(y.data(), n);
            for (u_int32_t i = 0; i < n; i++) {
                E.fr.mul(y[i], y[i], tables.cosetBR()[i]);
            }
            tables.fft().fftDITRevToNat(y.data(), n);

            ok = true;
            for (u_int32_t i = 0; i < n; i++) {
                ok = ok && E.fr.eq(x[i], y[i]);
            }
            report(ok, "%s fft pipeline equivalence n=%u", curve, n);
        }

        // The largest domain of the field has no coset to evaluate on: there
        // is no root of unity of twice its order. It is refused before any
        // table is built; the tables of that size take gigabytes.
        {
            Scalar rMinus1;
            u_int32_t twoAdicity = 0;

            setRMinus(rMinus1, 1);
            while (((rMinus1.v[twoAdicity / 64] >> (twoAdicity % 64)) & 1) == 0) {
                twoAdicity++;
            }

            if (twoAdicity < 32) {
                bool refused = false;

                try {
                    Tables tables(E, (u_int32_t)1 << twoAdicity);
                } catch (const std::range_error &) {
                    refused = true;
                }
                report(refused, "%s a domain of 2^%u is refused", curve, twoAdicity);
            } else {
                printf("     %s a domain of 2^%u does not fit a domain size: not tried\n", curve, twoAdicity);
            }
        }
    }

    // The registry that hands the tables to the provers.
    void registry()
    {
        typedef std::shared_ptr<const Tables> Handle;

        Handle a = Groth16::acquireDomainTables(E, 64);
        Handle b = Groth16::acquireDomainTables(E, 64);
        Handle c = Groth16::acquireDomainTables(E, 128);

        report(a && a == b, "%s provers of one domain size share the tables", curve);
        report(c && c != a && a->domainSize == 64 && c->domainSize == 128,
               "%s a prover of another size has its own", curve);

        // The registry does not hold the tables: they go with their last prover.
        std::weak_ptr<const Tables> watch = a;

        a.reset();
        const bool keptWhileHeld = !watch.expired();
        b.reset();
        report(keptWhileHeld && watch.expired(),
               "%s the tables are freed with their last prover, and not before", curve);

        // The next prover of that size gets them built again.
        {
            const Tables fresh(E, 64);

            a = Groth16::acquireDomainTables(E, 64);
            report(a && sameTable(*a, fresh), "%s the tables are built again after they were freed", curve);
        }

        // Provers made at the same moment from several threads.
        {
            const int nThreads = 8;
            const u_int32_t n = 4096;
            std::vector<Handle> got(nThreads);
            std::vector<std::thread> threads;
            std::atomic<bool> go(false);

            for (int t = 0; t < nThreads; t++) {
                threads.emplace_back([&, t] {
                    while (!go.load()) {
                        std::this_thread::yield();
                    }
                    got[t] = Groth16::acquireDomainTables(E, n);
                });
            }
            go.store(true);
            for (std::thread &thread : threads) {
                thread.join();
            }

            bool same = (bool)got[0];
            for (int t = 1; t < nThreads; t++) {
                same = same && got[t] == got[0];
            }
            report(same, "%s provers made from %d threads at once share the tables", curve, nThreads);

            const Tables fresh(E, n);
            report(same && sameTable(*got[0], fresh), "%s and the tables they share are complete", curve);
        }
    }

    void bench()
    {
        const int n = 1 << 20;
        const int reps = 5;

        std::vector<G1PointAffine> bases(n);
        std::vector<Scalar> scalars(n);

        fillBases(E.g1, bases.data(), n, 4096);

        printf("\n%s G1 MSM, n=%d (median of %d)\n", curve, n, reps);

        const Dist dists[] = { DIST_RAND254, DIST_WITNESS, DIST_IDEN3, DIST_BINARY, DIST_U64 };

        for (Dist d : dists) {
            fillScalars(scalars.data(), n, d);

            G1Point res;
            E.g1.multiMulByScalarMSM(res, bases.data(), (uint8_t *)scalars.data(), sizeof(Scalar), n); // warmup

            std::vector<double> times;
            for (int r = 0; r < reps; r++) {
                auto t0 = std::chrono::steady_clock::now();
                E.g1.multiMulByScalarMSM(res, bases.data(), (uint8_t *)scalars.data(), sizeof(Scalar), n);
                auto t1 = std::chrono::steady_clock::now();
                times.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
            }
            printf("  %-8s %8.2f ms\n", distName(d), medianMs(times));
        }

        // G2, smaller n
        const int n2 = 1 << 17;
        std::vector<G2PointAffine> bases2(n2);

        fillBases(E.g2, bases2.data(), n2, 4096);

        {
            std::vector<Scalar> scalars2(n2);

            printf("\n%s G2 MSM, n=%d (median of %d)\n", curve, n2, reps);

            const Dist dists2[] = { DIST_RAND254, DIST_WITNESS, DIST_IDEN3 };

            for (Dist d : dists2) {
                fillScalars(scalars2.data(), n2, d);

                G2Point res;
                E.g2.multiMulByScalarMSM(res, bases2.data(), (uint8_t *)scalars2.data(), sizeof(Scalar), n2);

                std::vector<double> times;
                for (int r = 0; r < reps; r++) {
                    auto t0 = std::chrono::steady_clock::now();
                    E.g2.multiMulByScalarMSM(res, bases2.data(), (uint8_t *)scalars2.data(), sizeof(Scalar), n2);
                    auto t1 = std::chrono::steady_clock::now();
                    times.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
                }
                printf("  %-8s %8.2f ms\n", distName(d), medianMs(times));
            }
        }

        // The witness phase of a proof both ways, in turns. It is what
        // Groth16::BATCHED_WITNESS_MSMS_MIN_THREADS is to be judged by on a
        // machine.
        {
            const u_int32_t nPublic = 100;
            const int repsW = 9;

            printf("\n%s witness MSMs, nVars=%d, %u threads (median of %d)\n",
                   curve, n2, ThreadPool::defaultPool().getThreadCount(), repsW);

            const Dist distsW[] = { DIST_BINARY, DIST_WITNESS, DIST_IDEN3, DIST_RAND254 };

            for (Dist d : distsW) {
                fillScalars(scalars.data(), n2, d);

                std::vector<double> times[2];

                for (int r = 0; r <= repsW; r++) {
                    for (int batched = 0; batched < 2; batched++) {
                        G1Point a, b1, c;
                        G2Point b2;

                        auto t0 = std::chrono::steady_clock::now();
                        Groth16::witnessMSMs(E, bases.data(), bases.data() + n2, bases2.data(),
                                             bases.data() + 2*n2, scalars.data(), n2, nPublic,
                                             batched != 0, a, b1, b2, c);
                        auto t1 = std::chrono::steady_clock::now();

                        if (r > 0) { // the first round is the warmup
                            times[batched].push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
                        }
                    }
                }

                const double sequential = medianMs(times[0]);
                const double batched = medianMs(times[1]);

                printf("  %-8s sequential %8.2f ms   batched %8.2f ms (%+.1f%%)\n",
                       distName(d), sequential, batched, 100 * (batched / sequential - 1));
            }
        }
    }
};

template <typename Engine>
void correctness(Engine &E, const char *curve)
{
    Suite<Engine> suite(E, curve);

    suite.correctness();
    suite.batchCorrectness();
    suite.fftEquivalence();
    suite.registry();
}

template <typename Engine>
void bench(Engine &E, const char *curve)
{
    Suite<Engine> suite(E, curve);

    suite.bench();
}

} // namespace

int main(int argc, char **argv)
{
    const unsigned int nThreads = ThreadPool::defaultPool().getThreadCount();

    printf("%u threads: prove() runs the witness MSMs %s\n\n", nThreads,
           nThreads >= Groth16::BATCHED_WITNESS_MSMS_MIN_THREADS ? "in one batch" : "one after another");

#ifndef RAPIDSNARK_NO_BN254
    correctness(AltBn128::Engine::engine, "bn254");
#endif
#ifndef RAPIDSNARK_NO_BLS12_381
    correctness(Bls12381::Engine::engine, "bls12381");
#endif

    if (failures) {
        printf("\n%d FAILURES\n", failures);
        return 1;
    }
    printf("\nall correctness tests passed\n");

    if (argc > 1 && strcmp(argv[1], "bench") == 0) {
#ifndef RAPIDSNARK_NO_BN254
        bench(AltBn128::Engine::engine, "bn254");
#endif
#ifndef RAPIDSNARK_NO_BLS12_381
        bench(Bls12381::Engine::engine, "bls12381");
#endif
    }
    return 0;
}
