// Checks the PLONK and FFLONK provers against snarkjs, on every curve in the
// build.
//
// The reference is testdata/plonk_fflonk: keys, witnesses and proofs made by
// snarkjs with known blinding values (see the README there). Given the same
// values a prover must give the same proof, which covers every commitment,
// challenge and evaluation. The pieces the provers are made of are checked on
// their own first: the roots of unity, the transcript, the polynomial
// operations and the blinding sources.
//
// Usage: test_plonk_fflonk_vectors <testdata/plonk_fflonk directory>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <gmp.h>
#include <nlohmann/json.hpp>

#ifndef RAPIDSNARK_NO_BN254
#include "alt_bn128.hpp"
#endif
#ifndef RAPIDSNARK_NO_BLS12_381
#include "bls12_381.hpp"
#endif

#include "binfile_utils.hpp"
#include "blinding.hpp"
#include "curve_utils.hpp"
#include "fft.hpp"
#include "fflonk.hpp"
#include "plonk.hpp"
#include "polynomial.hpp"
#include "transcript.hpp"
#include "wtns_utils.hpp"
#include "zkey_utils.hpp"

using json = nlohmann::json;

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool ok, const std::string &what)
{
    g_checks++;
    if (!ok) {
        g_failures++;
        std::cerr << "FAIL: " << what << std::endl;
    }
}

json readJson(const std::string &path)
{
    std::ifstream f(path);
    if (!f) {
        throw std::runtime_error("cannot open " + path);
    }
    return json::parse(f);
}

const char *const circuits[] = { "pub0", "pub1", "pub4", "sums" };

// A blinding source that hands out given values, in decimal, to make the
// proofs snarkjs made with them. It lives here and not in the library: a
// proof made with known blinding values gives away the witness.
template <typename Engine>
class FixedBlinding : public BlindingSource<Engine> {

    std::vector<typename Engine::FrElement> values;
    size_t used;

public:
    FixedBlinding(Engine &E, const std::vector<std::string> &decimals) : used(0) {
        typename Engine::FrElement max;
        this->maxValue(E, max);

        mpz_t n;
        mpz_init(n);

        for (const std::string &decimal : decimals) {
            typename Engine::FrElement value;
            memset((void *)value.v, 0, sizeof(value.v));

            const bool parsed = mpz_set_str(n, decimal.c_str(), 10) == 0;
            const bool fits = parsed && mpz_sgn(n) >= 0
                              && mpz_sizeinbase(n, 2) <= 8 * sizeof(value.v);
            if (fits) {
                mpz_export((void *)value.v, NULL, -1, sizeof(value.v[0]), 0, 0, n);
            }
            if (!fits || !this->lessOrEqual(value, max)) {
                mpz_clear(n);
                throw std::invalid_argument("Invalid blinding value: " + decimal);
            }
            values.push_back(value);
        }

        mpz_clear(n);
    }

    void next(typename Engine::FrElement &value) override {
        if (used == values.size()) {
            throw std::runtime_error("The prover asked for more blinding values than were given");
        }
        value = values[used++];
    }

    bool allUsed() const {
        return used == values.size();
    }
};

// The order of the scalar field, in decimal.
template <typename Engine>
std::string orderOfFr(Engine &E, int plus = 0)
{
    mpz_t r;
    mpz_init(r);
    E.fr.toMpz(r, E.fr.negOne());
    mpz_add_ui(r, r, 1);
    if (plus < 0) {
        mpz_sub_ui(r, r, -plus);
    } else {
        mpz_add_ui(r, r, plus);
    }
    char *s = mpz_get_str(NULL, 10, r);
    std::string decimal(s);
    free(s);
    mpz_clear(r);
    return decimal;
}

// A different element at each call; nothing random, so a failure repeats.
template <typename Engine>
struct Sequence {
    Engine &E;
    typename Engine::FrElement state;

    Sequence(Engine &_E, int seed) : E(_E) {
        E.fr.fromString(state, "1234567890123456789012345678901234567890123456789012345678901234567");
        E.fr.add(state, state, E.fr.set(seed));
    }

    typename Engine::FrElement next() {
        E.fr.square(state, state);
        E.fr.add(state, state, E.fr.set(7));
        return state;
    }

    std::vector<typename Engine::FrElement> poly(size_t size) {
        std::vector<typename Engine::FrElement> p(size);
        for (size_t i = 0; i < size; i++) {
            p[i] = next();
        }
        return p;
    }
};

template <typename Engine>
bool equal(Engine &E, const std::vector<typename Engine::FrElement> &a,
           const std::vector<typename Engine::FrElement> &b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); i++) {
        if (!E.fr.eq(a[i], b[i])) {
            return false;
        }
    }
    return true;
}

// a(X) (X^n - beta)
template <typename Engine>
std::vector<typename Engine::FrElement> mulByZerofier(
    Engine &E, const std::vector<typename Engine::FrElement> &a, size_t n,
    const typename Engine::FrElement &beta)
{
    std::vector<typename Engine::FrElement> p(a.size() + n, E.fr.zero());

    for (size_t i = 0; i < a.size(); i++) {
        typename Engine::FrElement t;
        E.fr.mul(t, a[i], beta);
        E.fr.sub(p[i], p[i], t);
        E.fr.add(p[i + n], p[i + n], a[i]);
    }
    return p;
}

// ffiasm's FFT must use the roots of unity that snarkjs does: the prover
// reads polynomials from the key that snarkjs evaluated on them.
template <typename Engine>
void testRoots(Engine &E, const std::string &curve, const char *w16, const char *w2)
{
    typedef typename Engine::FrElement FrElement;

    FFT<typename Engine::Fr> fft(1 << 16);
    FrElement expected;

    E.fr.fromString(expected, w16);
    check(E.fr.eq(fft.root(16, 1), expected), curve + ": the 2^16-th root of unity is snarkjs's");

    E.fr.fromString(expected, w2);
    check(E.fr.eq(fft.root(2, 1), expected), curve + ": the 4th root of unity is snarkjs's");

    bool chain = true;
    for (u_int32_t k = 16; k > 1; k--) {
        FrElement sq;
        E.fr.square(sq, fft.root(k, 1));
        chain = chain && E.fr.eq(sq, fft.root(k - 1, 1));
    }
    check(chain, curve + ": each root of unity is the square of the next");
    check(E.fr.eq(fft.root(1, 1), E.fr.negOne()), curve + ": the 2nd root of unity is -1");
    check(E.fr.eq(fft.root(16, 0), E.fr.one()), curve + ": the first point of a domain is 1");

    FrElement w5;
    E.fr.mul(w5, fft.root(16, 2), fft.root(16, 3));
    check(E.fr.eq(fft.root(16, 5), w5), curve + ": root(k, i) is the i-th power of root(k, 1)");
    check(E.fr.eq(fft.root(14, 3), fft.root(16, 12)), curve + ": a smaller domain is part of a larger one");

    // An FFT gives the values of a polynomial at 1, w, w^2, ...
    Sequence<Engine> seq(E, 1);
    std::vector<FrElement> coef = seq.poly(64);
    std::vector<FrElement> values(coef);
    fft.fft(values.data(), 64);

    bool evaluations = true;
    for (u_int64_t i = 0; i < 64; i++) {
        FrElement v;
        Polynomial::evaluate(E, v, coef.data(), coef.size(), fft.root(6, i));
        evaluations = evaluations && E.fr.eq(v, values[i]);
    }
    check(evaluations, curve + ": fft gives the values at the roots of unity, in order");

    fft.ifft(values.data(), 64);
    check(equal(E, values, coef), curve + ": ifft undoes fft");
}

template <typename Engine>
void testByteConversions(Engine &E, const std::string &curve)
{
    typedef typename Engine::FrElement FrElement;

    const size_t size = sizeof(FrElement);
    std::vector<uint8_t> bytes(size);
    std::vector<uint8_t> expected(size, 0);

    CurveUtils::toBigEndian(E.fr, E.fr.zero(), bytes.data());
    check(bytes == expected, curve + ": zero as bytes");

    expected[size - 1] = 1;
    CurveUtils::toBigEndian(E.fr, E.fr.one(), bytes.data());
    check(bytes == expected, curve + ": one as bytes");

    FrElement a;
    E.fr.fromString(a, "0102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f", 16);
    for (size_t i = 0; i < size; i++) {
        expected[i] = (uint8_t)i;
    }
    CurveUtils::toBigEndian(E.fr, a, bytes.data());
    check(bytes == expected, curve + ": bytes are big-endian");

    FrElement back;
    CurveUtils::fromBigEndianReduced(E.fr, back, bytes.data(), size);
    check(E.fr.eq(back, a), curve + ": bytes back to the element");

    // 2^256 - 1 is above the order of both fields.
    std::vector<uint8_t> ones(32, 0xff);
    FrElement reduced, twoTo256, expectedReduced;
    CurveUtils::fromBigEndianReduced(E.fr, reduced, ones.data(), ones.size());
    E.fr.fromString(twoTo256, "115792089237316195423570985008687907853269984665640564039457584007913129639936");
    E.fr.sub(expectedReduced, twoTo256, E.fr.one());
    check(E.fr.eq(reduced, expectedReduced), curve + ": bytes above the order are reduced");

    FrElement notOne;
    CurveUtils::fromBigEndianReduced(E.fr, notOne, ones.data(), ones.size());
    CurveUtils::toBigEndian(E.fr, notOne, bytes.data());
    check(bytes != ones, curve + ": a reduced value is below the order");

    // The point at infinity is all zeros.
    const size_t n8q = sizeof(typename Engine::F1Element);
    std::vector<uint8_t> point(2 * n8q, 0xaa);
    CurveUtils::g1ToUncompressed(E, E.g1.zeroAffine(), point.data());
    check(point == std::vector<uint8_t>(2 * n8q, 0), curve + ": the point at infinity as bytes");
    check(CurveUtils::g1ToJson(E, E.g1.zeroAffine()) == std::vector<std::string>({ "0", "1", "0" }),
          curve + ": the point at infinity in JSON");
}

template <typename Engine>
void testPolynomial(Engine &E, const std::string &curve)
{
    typedef typename Engine::FrElement FrElement;
    typedef std::vector<FrElement> Poly;

    Sequence<Engine> seq(E, 2);

    // 1 + 2 X + 3 X^2 at 5
    Poly small({ E.fr.set(1), E.fr.set(2), E.fr.set(3) });
    FrElement v;
    Polynomial::evaluate(E, v, small.data(), small.size(), E.fr.set(5));
    check(E.fr.eq(v, E.fr.set(86)), curve + ": evaluate");
    Polynomial::evaluate(E, v, small.data(), 0, E.fr.set(5));
    check(E.fr.isZero(v), curve + ": evaluate the empty polynomial");

    // A long polynomial is evaluated in chunks, on several threads.
    for (size_t size : { 4095, 4096, 4097, 50000 }) {
        Poly longPol = seq.poly(size);
        FrElement x = seq.next();
        FrElement expected = E.fr.zero();
        for (size_t i = size; i > 0; i--) {
            E.fr.mul(expected, expected, x);
            E.fr.add(expected, expected, longPol[i - 1]);
        }
        Polynomial::evaluate(E, v, longPol.data(), longPol.size(), x);
        check(E.fr.eq(v, expected), curve + ": evaluate a polynomial of " + std::to_string(size) + " coefficients");
    }

    Poly withZeros({ E.fr.set(1), E.fr.zero(), E.fr.set(3), E.fr.zero(), E.fr.zero() });
    check(Polynomial::degree(E, withZeros) == 2, curve + ": degree");
    check(Polynomial::degree(E, Poly(4, E.fr.zero())) == 0, curve + ": degree of the zero polynomial");

    // Blinding changes no value on the domain.
    {
        FFT<typename Engine::Fr> fft(16);
        Poly p = seq.poly(16);
        Poly blinded(p);
        Poly factors = seq.poly(3);
        Polynomial::blind(E, blinded, factors);
        check(blinded.size() == 19, curve + ": blind adds a coefficient for each factor");

        bool same = true;
        for (u_int64_t i = 0; i < 16; i++) {
            FrElement a, b;
            Polynomial::evaluate(E, a, p.data(), p.size(), fft.root(4, i));
            Polynomial::evaluate(E, b, blinded.data(), blinded.size(), fft.root(4, i));
            same = same && E.fr.eq(a, b);
        }
        check(same, curve + ": blind keeps the values on the domain");

        // (f0 + f1 X + f2 X^2)(X^16 - 1) was added.
        FrElement x = seq.next();
        FrElement a, b, f, zh, x16 = x;
        for (int i = 0; i < 4; i++) {
            E.fr.square(x16, x16);
        }
        E.fr.sub(zh, x16, E.fr.one());
        Polynomial::evaluate(E, a, p.data(), p.size(), x);
        Polynomial::evaluate(E, b, blinded.data(), blinded.size(), x);
        Polynomial::evaluate(E, f, factors.data(), factors.size(), x);
        E.fr.mul(f, f, zh);
        E.fr.add(a, a, f);
        check(E.fr.eq(a, b), curve + ": blind adds the factors times X^n - 1");
    }

    // a += k b, a += b, a -= b, a *= k
    {
        Poly a = seq.poly(5);
        Poly b = seq.poly(8);
        FrElement k = seq.next();
        FrElement x = seq.next();
        FrElement ea, eb, e, expected;
        Polynomial::evaluate(E, ea, a.data(), a.size(), x);
        Polynomial::evaluate(E, eb, b.data(), b.size(), x);

        Poly r(a);
        Polynomial::addScaled(E, r, b.data(), b.size(), k);
        Polynomial::evaluate(E, e, r.data(), r.size(), x);
        E.fr.mul(expected, eb, k);
        E.fr.add(expected, expected, ea);
        check(r.size() == 8 && E.fr.eq(e, expected), curve + ": addScaled");

        r = a;
        Polynomial::add(E, r, b.data(), b.size());
        Polynomial::evaluate(E, e, r.data(), r.size(), x);
        E.fr.add(expected, ea, eb);
        check(r.size() == 8 && E.fr.eq(e, expected), curve + ": add");

        r = b;
        Polynomial::sub(E, r, a.data(), a.size());
        Polynomial::evaluate(E, e, r.data(), r.size(), x);
        E.fr.sub(expected, eb, ea);
        check(r.size() == 8 && E.fr.eq(e, expected), curve + ": sub");

        r = a;
        Polynomial::mulScalar(E, r, k);
        Polynomial::evaluate(E, e, r.data(), r.size(), x);
        E.fr.mul(expected, ea, k);
        check(E.fr.eq(e, expected), curve + ": mulScalar");
    }

    // Division by X^n - beta
    for (size_t n : { 1, 3, 4 }) {
        const std::string name = curve + ": divByZerofier by X^" + std::to_string(n) + " - beta";
        Poly q = seq.poly(37);
        FrElement beta = seq.next();
        Poly p = mulByZerofier(E, q, n, beta);

        Poly expected(q);
        expected.resize(p.size(), E.fr.zero());

        Poly divided(p);
        Polynomial::divByZerofier(E, divided, n, beta);
        check(equal(E, divided, expected), name);

        // Any change in one coefficient leaves a remainder.
        for (size_t at : { (size_t)0, p.size() / 2, p.size() - 1 }) {
            Poly changed(p);
            E.fr.add(changed[at], changed[at], E.fr.one());
            bool thrown = false;
            try {
                Polynomial::divByZerofier(E, changed, n, beta);
            } catch (const std::runtime_error &e) {
                thrown = std::string(e.what()) == "Polynomial is not divisible";
            }
            check(thrown, name + " refuses a polynomial with a remainder (coefficient " + std::to_string(at) + ")");
        }
    }

    // Division by X^n - 1 of a polynomial of 4n coefficients, as the quotient
    // of PLONK needs it.
    {
        const size_t n = 16;
        Poly q = seq.poly(3 * n - 3);
        Poly p = mulByZerofier(E, q, n, E.fr.one());
        p.resize(4 * n, E.fr.zero());

        Poly divided(p);
        Polynomial::divZh(E, divided, n, 4);
        divided.resize(q.size());
        check(equal(E, divided, q), curve + ": divZh");

        for (size_t at : { (size_t)0, n, 2 * n + 5, 4 * n - 1 }) {
            Poly changed(p);
            E.fr.add(changed[at], changed[at], E.fr.one());
            bool thrown = false;
            try {
                Polynomial::divZh(E, changed, n, 4);
            } catch (const std::runtime_error &e) {
                thrown = std::string(e.what()) == "Polynomial is not divisible";
            }
            check(thrown, curve + ": divZh refuses a polynomial with a remainder (coefficient " + std::to_string(at) + ")");
        }
    }

    // P0(X^3) + X P1(X^3) + X^2 P2(X^3)
    {
        Poly p0 = seq.poly(7);
        Poly p1 = seq.poly(5);
        Poly p2 = seq.poly(6);
        Poly combined(21, E.fr.zero());
        Polynomial::interleave(E, combined, 3, 0, p0.data(), p0.size());
        Polynomial::interleave(E, combined, 3, 1, p1.data(), p1.size());
        Polynomial::interleave(E, combined, 3, 2, p2.data(), p2.size());

        FrElement x = seq.next();
        FrElement x2, x3, e0, e1, e2, expected, got;
        E.fr.square(x2, x);
        E.fr.mul(x3, x2, x);
        Polynomial::evaluate(E, e0, p0.data(), p0.size(), x3);
        Polynomial::evaluate(E, e1, p1.data(), p1.size(), x3);
        Polynomial::evaluate(E, e2, p2.data(), p2.size(), x3);
        E.fr.mul(e1, e1, x);
        E.fr.mul(e2, e2, x2);
        E.fr.add(expected, e0, e1);
        E.fr.add(expected, expected, e2);
        Polynomial::evaluate(E, got, combined.data(), combined.size(), x);
        check(E.fr.eq(got, expected), curve + ": interleave");

        bool thrown = false;
        try {
            Polynomial::interleave(E, combined, 3, 2, p0.data(), 8);
        } catch (const std::runtime_error &) {
            thrown = true;
        }
        check(thrown, curve + ": interleave refuses a polynomial that does not fit");
    }

    // The polynomial through given points
    for (size_t count : { 1, 2, 4, 6, 8 }) {
        const std::string name = curve + ": interpolate " + std::to_string(count) + " points";
        Poly xs = seq.poly(count);
        Poly ys = seq.poly(count);
        Poly p = Polynomial::interpolate(E, xs, ys);

        bool through = p.size() == count;
        for (size_t i = 0; through && i < count; i++) {
            FrElement value;
            Polynomial::evaluate(E, value, p.data(), p.size(), xs[i]);
            through = E.fr.eq(value, ys[i]);
        }
        check(through, name);

        // The values of a polynomial of that degree give the polynomial back.
        Poly original = seq.poly(count);
        for (size_t i = 0; i < count; i++) {
            Polynomial::evaluate(E, ys[i], original.data(), original.size(), xs[i]);
        }
        check(equal(E, Polynomial::interpolate(E, xs, ys), original), name + " of a polynomial");
    }
    {
        Poly xs({ E.fr.set(1), E.fr.set(2), E.fr.set(1) });
        Poly ys({ E.fr.set(1), E.fr.set(2), E.fr.set(3) });
        bool thrown = false;
        try {
            Polynomial::interpolate(E, xs, ys);
        } catch (const std::runtime_error &) {
            thrown = true;
        }
        check(thrown, curve + ": interpolate refuses a repeated point");
    }

    // Inverses, zeros included.
    for (size_t size : { 0, 1, 2, 1000 }) {
        Poly a = seq.poly(size);
        if (size > 2) {
            a[0] = E.fr.zero();
            a[size / 2] = E.fr.zero();
            a[size - 1] = E.fr.zero();
        }
        Poly inverses(a);
        Polynomial::batchInverse(E, inverses);

        bool ok = true;
        for (size_t i = 0; i < size; i++) {
            if (E.fr.isZero(a[i])) {
                ok = ok && E.fr.isZero(inverses[i]);
            } else {
                FrElement product;
                E.fr.mul(product, a[i], inverses[i]);
                ok = ok && E.fr.eq(product, E.fr.one());
            }
        }
        check(ok, curve + ": batchInverse of " + std::to_string(size) + " elements");
    }
    {
        Poly zeros(10, E.fr.zero());
        Polynomial::batchInverse(E, zeros);
        check(equal(E, zeros, Poly(10, E.fr.zero())), curve + ": batchInverse of zeros");
    }
}

template <typename Engine>
void testBlinding(Engine &E, const std::string &curve)
{
    typedef typename Engine::FrElement FrElement;

    FrElement max;
    E.fr.fromMontgomery(max, E.fr.negOne());

    // Random values are below the order, and are not all the same.
    {
        RandomBlinding<Engine> random(E);
        FrElement first, value;
        bool below = true;
        bool different = false;
        uint64_t highBits = 0;

        random.next(first);
        for (int i = 0; i < 2000; i++) {
            random.next(value);
            bool lessOrEqual = true;
            for (int j = Engine::Fr::N64 - 1; j >= 0; j--) {
                if (value.v[j] != max.v[j]) {
                    lessOrEqual = value.v[j] < max.v[j];
                    break;
                }
            }
            below = below && lessOrEqual;
            different = different || memcmp((void *)&first, (void *)&value, sizeof(value)) != 0;
            highBits |= value.v[Engine::Fr::N64 - 1];
        }
        check(below, curve + ": random blinding values are below the order");
        check(different, curve + ": random blinding values differ");
        // The values take the whole size of the order, not a byte less.
        check((highBits >> (Engine::Fr::MaxBits - 64 * (Engine::Fr::N64 - 1) - 1)) == 1,
              curve + ": random blinding values use every bit of the order");
    }

    // Given values come back as they are, limb by limb.
    {
        FixedBlinding<Engine> fixed(E, { "0", "1", "18446744073709551616", orderOfFr(E, -1) });
        FrElement value, expected;

        fixed.next(value);
        memset((void *)&expected, 0, sizeof(expected));
        check(memcmp((void *)&value, (void *)&expected, sizeof(value)) == 0, curve + ": fixed blinding 0");

        fixed.next(value);
        expected.v[0] = 1;
        check(memcmp((void *)&value, (void *)&expected, sizeof(value)) == 0, curve + ": fixed blinding 1");

        fixed.next(value);
        expected.v[0] = 0;
        expected.v[1] = 1;
        check(memcmp((void *)&value, (void *)&expected, sizeof(value)) == 0, curve + ": fixed blinding 2^64");

        check(!fixed.allUsed(), curve + ": fixed blinding knows a value is left");
        fixed.next(value);
        check(memcmp((void *)&value, (void *)&max, sizeof(value)) == 0, curve + ": fixed blinding r - 1");
        check(fixed.allUsed(), curve + ": fixed blinding knows all values were used");

        bool thrown = false;
        try {
            fixed.next(value);
        } catch (const std::runtime_error &) {
            thrown = true;
        }
        check(thrown, curve + ": fixed blinding refuses to give more values than it has");
    }

    const std::string tooLarge = "115792089237316195423570985008687907853269984665640564039457584007913129639936";
    for (const std::string &bad : { orderOfFr(E), orderOfFr(E, 1), tooLarge, std::string("-1"), std::string("abc"), std::string("") }) {
        bool thrown = false;
        try {
            FixedBlinding<Engine> fixed(E, { bad });
        } catch (const std::invalid_argument &) {
            thrown = true;
        }
        check(thrown, curve + ": fixed blinding refuses \"" + bad + "\"");
    }
}

template <typename Engine>
void g1FromJson(Engine &E, typename Engine::G1PointAffine &p, const json &j)
{
    if (j.at(2).get<std::string>() == "0") {
        E.g1.copy(p, E.g1.zeroAffine());
        return;
    }
    E.f1.fromString(p.x, j.at(0).get<std::string>());
    E.f1.fromString(p.y, j.at(1).get<std::string>());
}

// The challenges of a proof of snarkjs, computed from the key, the public
// signals and the proof alone, as a verifier would.
template <typename Engine>
void testPlonkTranscript(Engine &E, const std::string &name, ZKeyUtils::PlonkHeader &header, const json &testCase)
{
    typedef typename Engine::FrElement FrElement;
    typedef typename Engine::G1PointAffine G1PointAffine;

    const json &proof = testCase.at("proof");
    const json &expected = testCase.at("challenges");

    auto point = [&] (const char *key) {
        G1PointAffine p;
        g1FromJson(E, p, proof.at(key));
        return p;
    };
    auto scalar = [&] (const json &j) {
        FrElement s;
        E.fr.fromString(s, j.get<std::string>());
        return s;
    };

    G1PointAffine A = point("A"), B = point("B"), C = point("C"), Z = point("Z");
    G1PointAffine T1 = point("T1"), T2 = point("T2"), T3 = point("T3");

    Keccak256Transcript<Engine> transcript(E);
    FrElement beta, gamma, alpha, xi, v;

    transcript.addPolCommitment(*(G1PointAffine *)header.Qm);
    transcript.addPolCommitment(*(G1PointAffine *)header.Ql);
    transcript.addPolCommitment(*(G1PointAffine *)header.Qr);
    transcript.addPolCommitment(*(G1PointAffine *)header.Qo);
    transcript.addPolCommitment(*(G1PointAffine *)header.Qc);
    transcript.addPolCommitment(*(G1PointAffine *)header.S1);
    transcript.addPolCommitment(*(G1PointAffine *)header.S2);
    transcript.addPolCommitment(*(G1PointAffine *)header.S3);
    for (const json &pub : testCase.at("publicSignals")) {
        transcript.addScalar(scalar(pub));
    }
    transcript.addPolCommitment(A);
    transcript.addPolCommitment(B);
    transcript.addPolCommitment(C);
    transcript.getChallenge(beta);
    check(E.fr.toString(beta) == expected.at("beta").get<std::string>(), name + ": transcript gives beta");

    transcript.reset();
    transcript.addScalar(beta);
    transcript.getChallenge(gamma);
    check(E.fr.toString(gamma) == expected.at("gamma").get<std::string>(), name + ": transcript gives gamma");

    transcript.reset();
    transcript.addScalar(beta);
    transcript.addScalar(gamma);
    transcript.addPolCommitment(Z);
    transcript.getChallenge(alpha);
    check(E.fr.toString(alpha) == expected.at("alpha").get<std::string>(), name + ": transcript gives alpha");

    transcript.reset();
    transcript.addScalar(alpha);
    transcript.addPolCommitment(T1);
    transcript.addPolCommitment(T2);
    transcript.addPolCommitment(T3);
    transcript.getChallenge(xi);
    check(E.fr.toString(xi) == expected.at("xi").get<std::string>(), name + ": transcript gives xi");

    transcript.reset();
    transcript.addScalar(xi);
    for (const char *key : { "eval_a", "eval_b", "eval_c", "eval_s1", "eval_s2", "eval_zw" }) {
        transcript.addScalar(scalar(proof.at(key)));
    }
    transcript.getChallenge(v);
    check(E.fr.toString(v) == expected.at("v").get<std::string>(), name + ": transcript gives v");

    transcript.reset();
    bool thrown = false;
    try {
        transcript.getChallenge(v);
    } catch (const std::runtime_error &) {
        thrown = true;
    }
    check(thrown, name + ": an empty transcript gives no challenge");
}

template <typename Engine>
void testPlonk(Engine &E, const std::string &dir, const std::string &curveDir, const std::string &curveName)
{
    typedef typename Engine::FrElement FrElement;

    for (const char *circuit : circuits) {
        const std::string base = dir + "/" + curveDir + "/" + circuit + "/";
        const std::string name = curveDir + "/" + circuit + " plonk";

        const json vectors = readJson(base + "plonk_vectors.json");
        check(vectors.at("protocol") == "plonk" && vectors.at("curve") == curveName,
              name + ": the vectors are for this protocol and curve");

        BinFileUtils::BinFile zkey(base + "plonk.zkey", "zkey", 1);
        check(ZKeyUtils::protocolId(&zkey) == ZKeyUtils::PROTOCOL_PLONK, name + ": the key says it is PLONK");

        auto header = ZKeyUtils::loadPlonkHeader(&zkey);
        Plonk::Prover<Engine> prover(E, *header, zkey);

        BinFileUtils::BinFile wtns(base + "witness.wtns", "wtns", 2);
        auto wtnsHeader = WtnsUtils::loadHeader(&wtns);
        check(wtnsHeader->nVars == prover.witnessSize(), name + ": the witness has the size the key expects");
        const FrElement *wtnsData = (const FrElement *)wtns.getSectionData(2);

        size_t nCases = 0;
        for (const json &testCase : vectors.at("cases")) {
            const std::string caseName = name + ", " + testCase.at("name").get<std::string>() + " blinding";
            nCases++;

            testPlonkTranscript(E, caseName, *header, testCase);

            FixedBlinding<Engine> blinding(E, testCase.at("blinding").get<std::vector<std::string>>());
            Plonk::Challenges<Engine> challenges;
            auto proof = prover.prove(wtnsData, blinding, &challenges);

            check(blinding.allUsed(), caseName + ": uses as many blinding values as snarkjs");

            const json &expected = testCase.at("challenges");
            check(E.fr.toString(challenges.beta) == expected.at("beta").get<std::string>(), caseName + ": beta");
            check(E.fr.toString(challenges.gamma) == expected.at("gamma").get<std::string>(), caseName + ": gamma");
            check(E.fr.toString(challenges.alpha) == expected.at("alpha").get<std::string>(), caseName + ": alpha");
            check(E.fr.toString(challenges.xi) == expected.at("xi").get<std::string>(), caseName + ": xi");
            check(E.fr.toString(challenges.v) == expected.at("v").get<std::string>(), caseName + ": v");

            // Element by element first, to say which one differs. The proof
            // goes through its text, as it does to reach a file.
            const std::string text = proof->toJson().dump();
            const json got = json::parse(text);
            const json &want = testCase.at("proof");
            for (auto it = want.begin(); it != want.end(); ++it) {
                check(got.contains(it.key()) && got.at(it.key()) == it.value(), caseName + ": " + it.key());
            }
            check(got == want, caseName + ": the proof is snarkjs's");

            // Its members come in the order snarkjs writes them.
            size_t last = 0;
            bool ordered = true;
            for (const char *key : { "\"A\"", "\"B\"", "\"C\"", "\"Z\"", "\"T1\"", "\"T2\"", "\"T3\"",
                                     "\"Wxi\"", "\"Wxiw\"", "\"eval_a\"", "\"eval_b\"", "\"eval_c\"",
                                     "\"eval_s1\"", "\"eval_s2\"", "\"eval_zw\"", "\"protocol\"", "\"curve\"" }) {
                const size_t at = text.find(key);
                ordered = ordered && at != std::string::npos && at >= last;
                last = at;
            }
            check(ordered, caseName + ": the members of the proof are in snarkjs's order");
        }
        check(nCases == 3, name + ": three blinding sets");

        // Random blinding: a different proof each time.
        {
            RandomBlinding<Engine> random(E);
            const json first = json::parse(prover.prove(wtnsData, random)->toJson().dump());
            const json second = json::parse(prover.prove(wtnsData, random)->toJson().dump());
            const json &reference = vectors.at("cases").at(0).at("proof");

            check(first != second, name + ": two proofs of the same witness differ");
            for (const char *key : { "A", "B", "C", "Z", "T1", "T2", "T3", "Wxi", "Wxiw",
                                     "eval_a", "eval_b", "eval_c", "eval_zw" }) {
                check(first.at(key) != second.at(key) && first.at(key) != reference.at(key),
                      name + ": " + key + " changes with the blinding");
            }
        }

        // A witness that does not satisfy the circuit is refused, as snarkjs does.
        {
            BinFileUtils::BinFile badWtns(base + "bad_witness.wtns", "wtns", 2);
            const FrElement *badData = (const FrElement *)badWtns.getSectionData(2);
            RandomBlinding<Engine> random(E);

            std::string error;
            try {
                prover.prove(badData, random);
            } catch (const std::exception &e) {
                error = e.what();
            }
            check(!error.empty(), name + ": a witness that does not satisfy the circuit is refused");
            check(error == vectors.at("badWitnessError").get<std::string>(),
                  name + ": with snarkjs's message (got \"" + error + "\")");
        }
    }
}

// The challenges of an FFLONK proof of snarkjs, computed from the key, the
// public signals and the proof alone, as a verifier would.
template <typename Engine>
void testFflonkTranscript(Engine &E, const std::string &name, ZKeyUtils::FflonkHeader &header, const json &testCase)
{
    typedef typename Engine::FrElement FrElement;
    typedef typename Engine::G1PointAffine G1PointAffine;

    const json &polynomials = testCase.at("proof").at("polynomials");
    const json &evaluations = testCase.at("proof").at("evaluations");
    const json &expected = testCase.at("challenges");

    auto point = [&] (const char *key) {
        G1PointAffine p;
        g1FromJson(E, p, polynomials.at(key));
        return p;
    };
    auto scalar = [&] (const json &j) {
        FrElement s;
        E.fr.fromString(s, j.get<std::string>());
        return s;
    };

    G1PointAffine C1 = point("C1"), C2 = point("C2"), W1 = point("W1");

    Keccak256Transcript<Engine> transcript(E);
    FrElement beta, gamma, xiSeed, alpha, y;

    transcript.addPolCommitment(*(G1PointAffine *)header.C0);
    for (const json &pub : testCase.at("publicSignals")) {
        transcript.addScalar(scalar(pub));
    }
    transcript.addPolCommitment(C1);
    transcript.getChallenge(beta);
    check(E.fr.toString(beta) == expected.at("beta").get<std::string>(), name + ": transcript gives beta");

    transcript.reset();
    transcript.addScalar(beta);
    transcript.getChallenge(gamma);
    check(E.fr.toString(gamma) == expected.at("gamma").get<std::string>(), name + ": transcript gives gamma");

    transcript.reset();
    transcript.addScalar(gamma);
    transcript.addPolCommitment(C2);
    transcript.getChallenge(xiSeed);
    check(E.fr.toString(xiSeed) == expected.at("xiSeed").get<std::string>(), name + ": transcript gives xiSeed");

    transcript.reset();
    transcript.addScalar(xiSeed);
    for (const char *key : { "ql", "qr", "qm", "qo", "qc", "s1", "s2", "s3", "a", "b", "c", "z", "zw", "t1w", "t2w" }) {
        transcript.addScalar(scalar(evaluations.at(key)));
    }
    transcript.getChallenge(alpha);
    check(E.fr.toString(alpha) == expected.at("alpha").get<std::string>(), name + ": transcript gives alpha");

    transcript.reset();
    transcript.addScalar(alpha);
    transcript.addPolCommitment(W1);
    transcript.getChallenge(y);
    check(E.fr.toString(y) == expected.at("y").get<std::string>(), name + ": transcript gives y");
}

template <typename Engine>
void testFflonk(Engine &E, const std::string &dir, const std::string &curveDir, const std::string &curveName)
{
    typedef typename Engine::FrElement FrElement;

    for (const char *circuit : circuits) {
        const std::string base = dir + "/" + curveDir + "/" + circuit + "/";
        const std::string name = curveDir + "/" + circuit + " fflonk";

        const json vectors = readJson(base + "fflonk_vectors.json");
        check(vectors.at("protocol") == "fflonk" && vectors.at("curve") == curveName,
              name + ": the vectors are for this protocol and curve");

        BinFileUtils::BinFile zkey(base + "fflonk.zkey", "zkey", 1);
        check(ZKeyUtils::protocolId(&zkey) == ZKeyUtils::PROTOCOL_FFLONK, name + ": the key says it is FFLONK");

        auto header = ZKeyUtils::loadFflonkHeader(&zkey);
        Fflonk::Prover<Engine> prover(E, *header, zkey);

        BinFileUtils::BinFile wtns(base + "witness.wtns", "wtns", 2);
        auto wtnsHeader = WtnsUtils::loadHeader(&wtns);
        check(wtnsHeader->nVars == prover.witnessSize(), name + ": the witness has the size the key expects");
        const FrElement *wtnsData = (const FrElement *)wtns.getSectionData(2);

        size_t nCases = 0;
        for (const json &testCase : vectors.at("cases")) {
            const std::string caseName = name + ", " + testCase.at("name").get<std::string>() + " blinding";
            nCases++;

            testFflonkTranscript(E, caseName, *header, testCase);

            FixedBlinding<Engine> blinding(E, testCase.at("blinding").get<std::vector<std::string>>());
            Fflonk::Challenges<Engine> challenges;
            auto proof = prover.prove(wtnsData, blinding, &challenges);

            check(blinding.allUsed(), caseName + ": uses as many blinding values as snarkjs");

            const json &expected = testCase.at("challenges");
            check(E.fr.toString(challenges.beta) == expected.at("beta").get<std::string>(), caseName + ": beta");
            check(E.fr.toString(challenges.gamma) == expected.at("gamma").get<std::string>(), caseName + ": gamma");
            check(E.fr.toString(challenges.xiSeed) == expected.at("xiSeed").get<std::string>(), caseName + ": xiSeed");
            check(E.fr.toString(challenges.alpha) == expected.at("alpha").get<std::string>(), caseName + ": alpha");
            check(E.fr.toString(challenges.y) == expected.at("y").get<std::string>(), caseName + ": y");

            // Element by element first, to say which one differs. The proof
            // goes through its text, as it does to reach a file.
            const std::string text = proof->toJson().dump();
            const json got = json::parse(text);
            const json &want = testCase.at("proof");
            for (const char *group : { "polynomials", "evaluations" }) {
                for (auto it = want.at(group).begin(); it != want.at(group).end(); ++it) {
                    check(got.contains(group) && got.at(group).contains(it.key()) && got.at(group).at(it.key()) == it.value(),
                          caseName + ": " + it.key());
                }
            }
            check(got == want, caseName + ": the proof is snarkjs's");

            // Its members come in the order snarkjs writes them.
            size_t last = 0;
            bool ordered = true;
            for (const char *key : { "\"polynomials\"", "\"C1\"", "\"C2\"", "\"W1\"", "\"W2\"", "\"evaluations\"",
                                     "\"ql\"", "\"qr\"", "\"qm\"", "\"qo\"", "\"qc\"", "\"s1\"", "\"s2\"", "\"s3\"",
                                     "\"a\"", "\"b\"", "\"c\"", "\"z\"", "\"zw\"", "\"t1w\"", "\"t2w\"", "\"inv\"",
                                     "\"protocol\"", "\"curve\"" }) {
                const size_t at = text.find(key);
                ordered = ordered && at != std::string::npos && at >= last;
                last = at;
            }
            check(ordered, caseName + ": the members of the proof are in snarkjs's order");
        }
        check(nCases == 3, name + ": three blinding sets");

        // Random blinding: a different proof each time.
        {
            RandomBlinding<Engine> random(E);
            const json first = json::parse(prover.prove(wtnsData, random)->toJson().dump());
            const json second = json::parse(prover.prove(wtnsData, random)->toJson().dump());
            const json &reference = vectors.at("cases").at(0).at("proof");

            check(first != second, name + ": two proofs of the same witness differ");
            for (const char *key : { "C1", "C2", "W1", "W2" }) {
                check(first.at("polynomials").at(key) != second.at("polynomials").at(key)
                      && first.at("polynomials").at(key) != reference.at("polynomials").at(key),
                      name + ": " + key + " changes with the blinding");
            }
            for (const char *key : { "a", "b", "c", "z", "zw", "t1w", "t2w", "inv" }) {
                check(first.at("evaluations").at(key) != second.at("evaluations").at(key)
                      && first.at("evaluations").at(key) != reference.at("evaluations").at(key),
                      name + ": " + key + " changes with the blinding");
            }
        }

        // A witness that does not satisfy the circuit is refused, as snarkjs does.
        {
            BinFileUtils::BinFile badWtns(base + "bad_witness.wtns", "wtns", 2);
            const FrElement *badData = (const FrElement *)badWtns.getSectionData(2);
            RandomBlinding<Engine> random(E);

            std::string error;
            try {
                prover.prove(badData, random);
            } catch (const std::exception &e) {
                error = e.what();
            }
            check(!error.empty(), name + ": a witness that does not satisfy the circuit is refused");
            check(error == vectors.at("badWitnessError").get<std::string>(),
                  name + ": with snarkjs's message (got \"" + error + "\")");
        }
    }
}

template <typename Engine>
void testCurve(Engine &E, const std::string &dir, const std::string &curveDir, const std::string &curveName,
               const char *w16, const char *w2)
{
    testRoots(E, curveDir, w16, w2);
    testByteConversions(E, curveDir);
    testPolynomial(E, curveDir);
    testBlinding(E, curveDir);
    testPlonk(E, dir, curveDir, curveName);
    testFflonk(E, dir, curveDir, curveName);
}

} // namespace

int main(int argc, char **argv)
{
    if (argc != 2) {
        std::cerr << "Usage: test_plonk_fflonk_vectors <testdata/plonk_fflonk directory>" << std::endl;
        return 2;
    }

    const std::string dir = argv[1];

    try {
        // The roots are Fr.w[16] and Fr.w[2] of ffjavascript, which snarkjs uses.
#ifndef RAPIDSNARK_NO_BN254
        testCurve(AltBn128::Engine::engine, dir, "bn254", "bn128",
                  "421743594562400382753388642386256516545992082196004333756405989743524594615",
                  "21888242871839275217838484774961031246007050428528088939761107053157389710902");
#endif
#ifndef RAPIDSNARK_NO_BLS12_381
        testCurve(Bls12381::Engine::engine, dir, "bls12381", "bls12381",
                  "46605497109352149548364111935960392432509601054990529243781317021485154656122",
                  "3465144826073652318776269530687742778270252468765361963008");
#endif
    } catch (const std::exception &e) {
        std::cerr << "ERROR: " << e.what() << std::endl;
        return 1;
    }

    std::cout << g_checks << " checks, " << g_failures << " failed" << std::endl;
    return g_failures == 0 ? 0 : 1;
}
