#ifndef POLYNOMIAL_HPP
#define POLYNOMIAL_HPP

#include <atomic>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <vector>

#include "misc.hpp"

// Operations on polynomials over the scalar field, given by their
// coefficients from the constant term up, in Montgomery form. They are the
// ones snarkjs's PLONK and FFLONK provers use.
//
// None of these may be called from inside ThreadPool::parallelFor: they run
// their own loops on the pool, which does not nest. Nothing throws or
// allocates inside those loops: an exception there would end the program.
namespace Polynomial {

    // Index of the highest coefficient that is not zero; 0 for the zero polynomial.
    template <typename Engine>
    uint64_t degree(Engine &E, const std::vector<typename Engine::FrElement> &coef) {
        for (uint64_t i = coef.size(); i > 1; i--) {
            if (!E.fr.isZero(coef[i - 1])) {
                return i - 1;
            }
        }
        return 0;
    }

    // The value of the polynomial at a point.
    template <typename Engine>
    void evaluate(
        Engine &E,
        typename Engine::FrElement &result,
        const typename Engine::FrElement *coef,
        uint64_t size,
        const typename Engine::FrElement &point)
    {
        typedef typename Engine::FrElement FrElement;

        // Horner's rule over coefficients [begin, end): the value of the
        // polynomial they make when the first of them is the constant term.
        auto horner = [&] (uint64_t begin, uint64_t end) {
            FrElement res = E.fr.zero();

            for (uint64_t i = end; i > begin; i--) {
                E.fr.mul(res, res, point);
                E.fr.add(res, res, coef[i - 1]);
            }
            return res;
        };

        // A short polynomial is not worth the threads.
        if (size < 4096) {
            E.fr.copy(result, horner(0, size));
            return;
        }

        // The pool splits the coefficients in chunks. The value is the sum of
        // the value of each chunk times the power of the point it starts at.
        std::mutex mutex;
        FrElement total = E.fr.zero();

        ThreadPool::defaultPool().parallelFor(0, size, [&] (int64_t begin, int64_t end, uint64_t idThread) {
            FrElement part = horner(begin, end);

            if (begin > 0) {
                FrElement shift;
                uint64_t exponent = begin;
                E.fr.exp(shift, point, (uint8_t *)&exponent, sizeof(exponent));
                E.fr.mul(part, part, shift);
            }

            std::lock_guard<std::mutex> lock(mutex);
            E.fr.add(total, total, part);
        });

        E.fr.copy(result, total);
    }

    // Adds (f0 + f1 X + ...)(X^n - 1), with n the size of the polynomial. It
    // grows by one coefficient for each factor. The values at the n-th roots
    // of unity do not change.
    template <typename Engine>
    void blind(
        Engine &E,
        std::vector<typename Engine::FrElement> &coef,
        const std::vector<typename Engine::FrElement> &factors)
    {
        const uint64_t n = coef.size();

        coef.resize(n + factors.size(), E.fr.zero());
        for (uint64_t i = 0; i < factors.size(); i++) {
            E.fr.add(coef[n + i], coef[n + i], factors[i]);
            E.fr.sub(coef[i], coef[i], factors[i]);
        }
    }

    // a += k b. The result has the size of the longer of the two.
    template <typename Engine>
    void addScaled(
        Engine &E,
        std::vector<typename Engine::FrElement> &a,
        const typename Engine::FrElement *b,
        uint64_t bSize,
        const typename Engine::FrElement &k)
    {
        if (a.size() < bSize) {
            a.resize(bSize, E.fr.zero());
        }
        ThreadPool::defaultPool().parallelFor(0, bSize, [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t i = begin; i < end; i++) {
                typename Engine::FrElement t;
                E.fr.mul(t, b[i], k);
                E.fr.add(a[i], a[i], t);
            }
        });
    }

    // a += b
    template <typename Engine>
    void add(
        Engine &E,
        std::vector<typename Engine::FrElement> &a,
        const typename Engine::FrElement *b,
        uint64_t bSize)
    {
        if (a.size() < bSize) {
            a.resize(bSize, E.fr.zero());
        }
        ThreadPool::defaultPool().parallelFor(0, bSize, [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t i = begin; i < end; i++) {
                E.fr.add(a[i], a[i], b[i]);
            }
        });
    }

    // a -= b
    template <typename Engine>
    void sub(
        Engine &E,
        std::vector<typename Engine::FrElement> &a,
        const typename Engine::FrElement *b,
        uint64_t bSize)
    {
        if (a.size() < bSize) {
            a.resize(bSize, E.fr.zero());
        }
        ThreadPool::defaultPool().parallelFor(0, bSize, [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t i = begin; i < end; i++) {
                E.fr.sub(a[i], a[i], b[i]);
            }
        });
    }

    // a *= k
    template <typename Engine>
    void mulScalar(
        Engine &E,
        std::vector<typename Engine::FrElement> &a,
        const typename Engine::FrElement &k)
    {
        ThreadPool::defaultPool().parallelFor(0, a.size(), [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t i = begin; i < end; i++) {
                E.fr.mul(a[i], a[i], k);
            }
        });
    }

    // Divides by X^n - beta, in place. The polynomial keeps its size, with its
    // n highest coefficients zero. Throws when the division is not exact.
    template <typename Engine>
    void divByZerofier(
        Engine &E,
        std::vector<typename Engine::FrElement> &coef,
        uint64_t n,
        const typename Engine::FrElement &beta)
    {
        const uint64_t size = coef.size();
        if (size < n) {
            throw std::runtime_error("Polynomial is not divisible");
        }

        typename Engine::FrElement invBeta;
        E.fr.inv(invBeta, beta);

        // With P = Q (X^n - beta): Q[i] = (Q[i-n] - P[i]) / beta, taking
        // Q[i-n] as zero for i < n. Each residue of i modulo n is a chain of
        // its own.
        std::atomic<bool> divisible(true);
        const uint64_t chains = n < size ? n : size;

        ThreadPool::defaultPool().parallelFor(0, chains, [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t c = begin; c < end; c++) {
                typename Engine::FrElement prev = E.fr.zero();

                for (uint64_t i = c; i < size; i += n) {
                    typename Engine::FrElement q;
                    E.fr.sub(q, prev, coef[i]);
                    E.fr.mul(q, q, invBeta);
                    E.fr.copy(coef[i], q);
                    E.fr.copy(prev, q);

                    if (i + n >= size && !E.fr.isZero(q)) {
                        divisible = false;
                    }
                }
            }
        });

        if (!divisible) {
            throw std::runtime_error("Polynomial is not divisible");
        }
    }

    // Divides by X^n - 1 a polynomial of size n * extensions, in place, as
    // snarkjs's divZh: the quotient must have degree n * (extensions - 1) -
    // extensions at most.
    template <typename Engine>
    void divZh(
        Engine &E,
        std::vector<typename Engine::FrElement> &coef,
        uint64_t n,
        uint64_t extensions)
    {
        const uint64_t size = coef.size();
        const uint64_t maxDegree = n * (extensions - 1) - extensions;
        std::atomic<bool> divisible(true);

        ThreadPool::defaultPool().parallelFor(0, n, [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t c = begin; c < end; c++) {
                typename Engine::FrElement prev = E.fr.zero();

                for (uint64_t i = c; i < size; i += n) {
                    typename Engine::FrElement q;
                    E.fr.sub(q, prev, coef[i]);
                    E.fr.copy(coef[i], q);
                    E.fr.copy(prev, q);

                    if (i >= n && i > maxDegree && !E.fr.isZero(q)) {
                        divisible = false;
                    }
                }
            }
        });

        if (!divisible) {
            throw std::runtime_error("Polynomial is not divisible");
        }
    }

    // Replaces every element by its inverse. Zeros stay zero.
    template <typename Engine>
    void batchInverse(Engine &E, std::vector<typename Engine::FrElement> &a) {
        // One inversion for each chunk of the pool, by Montgomery's trick:
        // the inverse of the product of the chunk, unwound element by element.
        // prefix[i] is the product of the elements of the chunk before i.
        std::vector<typename Engine::FrElement> prefix(a.size());

        ThreadPool::defaultPool().parallelFor(0, a.size(), [&] (int64_t begin, int64_t end, uint64_t idThread) {
            typename Engine::FrElement acc = E.fr.one();

            for (int64_t i = begin; i < end; i++) {
                E.fr.copy(prefix[i], acc);
                if (!E.fr.isZero(a[i])) {
                    E.fr.mul(acc, acc, a[i]);
                }
            }

            E.fr.inv(acc, acc);

            for (int64_t i = end; i > begin; i--) {
                if (E.fr.isZero(a[i - 1])) {
                    continue;
                }
                typename Engine::FrElement inverse;
                E.fr.mul(inverse, acc, prefix[i - 1]);
                E.fr.mul(acc, acc, a[i - 1]);
                E.fr.copy(a[i - 1], inverse);
            }
        });
    }

    // Writes pol into combined as the term X^j pol(X^k): coefficient i of pol
    // becomes coefficient i * k + j. With k polynomials, one for each j below
    // k, this builds P0(X^k) + X P1(X^k) + ... + X^(k-1) P(k-1)(X^k), which is
    // how FFLONK packs several polynomials into one commitment.
    template <typename Engine>
    void interleave(
        Engine &E,
        std::vector<typename Engine::FrElement> &combined,
        uint64_t k,
        uint64_t j,
        const typename Engine::FrElement *pol,
        uint64_t size)
    {
        if (j >= k || (size > 0 && (size - 1) * k + j >= combined.size())) {
            throw std::runtime_error("Polynomial does not fit in the combined polynomial");
        }
        ThreadPool::defaultPool().parallelFor(0, size, [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t i = begin; i < end; i++) {
                E.fr.copy(combined[i * k + j], pol[i]);
            }
        });
    }

    // The polynomial of degree below the number of points that takes the
    // value ys[i] at xs[i]. It is for a handful of points, all different.
    template <typename Engine>
    std::vector<typename Engine::FrElement> interpolate(
        Engine &E,
        const std::vector<typename Engine::FrElement> &xs,
        const std::vector<typename Engine::FrElement> &ys)
    {
        typedef typename Engine::FrElement FrElement;

        const size_t count = xs.size();
        std::vector<FrElement> result(count, E.fr.zero());

        if (ys.size() != count) {
            throw std::runtime_error("Interpolation needs a value for each point");
        }

        // Lagrange: the sum of ys[i] N_i(X) / N_i(xs[i]), with N_i the product
        // of (X - xs[j]) over the other points.
        for (size_t i = 0; i < count; i++) {
            std::vector<FrElement> numerator(1, E.fr.one());

            for (size_t j = 0; j < count; j++) {
                if (j == i) {
                    continue;
                }
                // numerator *= X - xs[j]
                numerator.push_back(E.fr.zero());
                for (size_t d = numerator.size() - 1; d > 0; d--) {
                    FrElement t;
                    E.fr.mul(t, numerator[d], xs[j]);
                    E.fr.sub(numerator[d], numerator[d - 1], t);
                }
                E.fr.mul(numerator[0], numerator[0], xs[j]);
                E.fr.neg(numerator[0], numerator[0]);
            }

            FrElement denominator, factor;
            evaluate(E, denominator, numerator.data(), numerator.size(), xs[i]);
            if (E.fr.isZero(denominator)) {
                throw std::runtime_error("Interpolation points are not all different");
            }
            E.fr.div(factor, ys[i], denominator);

            for (size_t d = 0; d < numerator.size(); d++) {
                FrElement t;
                E.fr.mul(t, numerator[d], factor);
                E.fr.add(result[d], result[d], t);
            }
        }
        return result;
    }

    // The commitment of the polynomial: the sum of coef[i] * ptau[i].
    template <typename Engine>
    void commit(
        Engine &E,
        typename Engine::G1PointAffine &commitment,
        const std::vector<typename Engine::FrElement> &coef,
        typename Engine::G1PointAffine *ptau)
    {
        std::vector<typename Engine::FrElement> scalars(coef.size());

        ThreadPool::defaultPool().parallelFor(0, coef.size(), [&] (int64_t begin, int64_t end, uint64_t idThread) {
            for (int64_t i = begin; i < end; i++) {
                E.fr.fromMontgomery(scalars[i], coef[i]);
            }
        });

        typename Engine::G1Point sum;
        E.g1.multiMulByScalarMSM(sum, ptau, (uint8_t *)scalars.data(), sizeof(scalars[0]), scalars.size());
        E.g1.copy(commitment, sum);
    }
}

#endif // POLYNOMIAL_HPP
