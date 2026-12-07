// Checks the BLS12-381 group arithmetic the Groth16 prover runs (addition,
// scalar multiplication and MSM in G1 and G2) and the verifier's pairing and
// point checks against published vectors:
//
//  - EIP-2537 (ethereum/EIPs assets/eip-2537): G1/G2 addition, scalar
//    multiplication, multi-scalar multiplication and pairing checks, with
//    expected results produced by independent implementations, and pairing
//    inputs with points off the curve or outside the subgroup.
//  - zkcrypto bls12_381, reused by arkworks ark-bls12-381: k*G for
//    k = 0..999 in G1 and G2.
//
// See testdata/bls12381/vectors/README.md for provenance.
//
// Usage: test_bls12_381_vectors <testdata/bls12381/vectors directory>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include <gmp.h>
#include <nlohmann/json.hpp>

#include "bls12_381.hpp"
#include "groth16.hpp"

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

std::vector<uint8_t> readFile(const std::string &path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        throw std::runtime_error("cannot open " + path);
    }
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

std::vector<uint8_t> fromHex(const std::string &hex)
{
    if (hex.size() % 2 != 0) {
        throw std::runtime_error("odd-length hex string");
    }
    std::vector<uint8_t> out(hex.size() / 2);
    for (size_t i = 0; i < out.size(); i++) {
        out[i] = (uint8_t)std::stoul(hex.substr(2 * i, 2), nullptr, 16);
    }
    return out;
}

void fqFromBigEndian(Bls12381::F1Element &r, const uint8_t *p, size_t len)
{
    mpz_t m;
    mpz_init(m);
    mpz_import(m, len, 1, 1, 1, 0, p);
    Bls12381::F1.fromMpz(r, m);
    mpz_clear(m);
}

// Group-specific decoding, so the checks below are written once for G1 and G2.

struct G1 {
    typedef Curve<RawBls12381Fq> CurveT;
    static CurveT &curve() { return Bls12381::G1; }
    static const char *name() { return "G1"; }

    // EIP-2537: x || y, each 64 big-endian bytes with the top 16 zero.
    // The point at infinity is all zeros, which is also ffiasm's affine zero.
    static const size_t eipPointBytes = 128;
    static void decodeEip(CurveT::PointAffine &r, const uint8_t *p)
    {
        fqFromBigEndian(r.x, p + 16, 48);
        fqFromBigEndian(r.y, p + 64 + 16, 48);
    }

    // zkcrypto uncompressed: x || y, 48 big-endian bytes each; the top three
    // bits of the first byte are flags (0x40 = point at infinity).
    static const size_t zkcryptoPointBytes = 96;
    static void decodeZkcrypto(CurveT::PointAffine &r, const uint8_t *p)
    {
        if (p[0] & 0x40) {
            curve().copy(r, curve().zeroAffine());
            return;
        }
        uint8_t x[48];
        std::memcpy(x, p, 48);
        x[0] &= 0x1f;
        fqFromBigEndian(r.x, x, 48);
        fqFromBigEndian(r.y, p + 48, 48);
    }
};

struct G2 {
    typedef Curve< F2Field<RawBls12381Fq> > CurveT;
    static CurveT &curve() { return Bls12381::G2; }
    static const char *name() { return "G2"; }

    // EIP-2537: x.c0 || x.c1 || y.c0 || y.c1, each 64 bytes as in G1.
    static const size_t eipPointBytes = 256;
    static void decodeEip(CurveT::PointAffine &r, const uint8_t *p)
    {
        fqFromBigEndian(r.x.a, p + 16, 48);
        fqFromBigEndian(r.x.b, p + 64 + 16, 48);
        fqFromBigEndian(r.y.a, p + 128 + 16, 48);
        fqFromBigEndian(r.y.b, p + 192 + 16, 48);
    }

    // zkcrypto uncompressed: x.c1 || x.c0 || y.c1 || y.c0 (c1 first), flags as in G1.
    static const size_t zkcryptoPointBytes = 192;
    static void decodeZkcrypto(CurveT::PointAffine &r, const uint8_t *p)
    {
        if (p[0] & 0x40) {
            curve().copy(r, curve().zeroAffine());
            return;
        }
        uint8_t xc1[48];
        std::memcpy(xc1, p, 48);
        xc1[0] &= 0x1f;
        fqFromBigEndian(r.x.b, xc1, 48);
        fqFromBigEndian(r.x.a, p + 48, 48);
        fqFromBigEndian(r.y.b, p + 96, 48);
        fqFromBigEndian(r.y.a, p + 144, 48);
    }
};

template <typename G>
bool sameAffine(typename G::CurveT::Point &p, typename G::CurveT::PointAffine &expected)
{
    typename G::CurveT &c = G::curve();
    typename G::CurveT::PointAffine a;
    c.copy(a, p);
    return c.F.eq(a.x, expected.x) && c.F.eq(a.y, expected.y);
}

// EIP-2537 scalars are 32 big-endian bytes and need not be below r; the MSM
// takes little-endian scalars of any width.
void eipScalarToLittleEndian(uint8_t *le, const uint8_t *be)
{
    for (int i = 0; i < 32; i++) {
        le[i] = be[31 - i];
    }
}

json readVectors(const std::string &path)
{
    std::vector<uint8_t> bytes = readFile(path);
    return json::parse(bytes.begin(), bytes.end());
}

template <typename G>
void eipAdd(const std::string &path)
{
    typename G::CurveT &c = G::curve();
    for (const auto &v : readVectors(path)) {
        auto in = fromHex(v["Input"]);
        auto expectedBytes = fromHex(v["Expected"]);
        typename G::CurveT::PointAffine p1, p2, expected;
        G::decodeEip(p1, in.data());
        G::decodeEip(p2, in.data() + G::eipPointBytes);
        G::decodeEip(expected, expectedBytes.data());

        typename G::CurveT::Point r;
        c.add(r, p1, p2);
        check(sameAffine<G>(r, expected), path + ": " + v["Name"].get<std::string>());
    }
}

template <typename G>
void eipMul(const std::string &path)
{
    typename G::CurveT &c = G::curve();
    for (const auto &v : readVectors(path)) {
        auto in = fromHex(v["Input"]);
        auto expectedBytes = fromHex(v["Expected"]);
        typename G::CurveT::PointAffine p, expected;
        G::decodeEip(p, in.data());
        G::decodeEip(expected, expectedBytes.data());
        uint8_t scalar[32];
        eipScalarToLittleEndian(scalar, in.data() + G::eipPointBytes);

        typename G::CurveT::Point r;
        c.mulByScalar(r, p, scalar, 32);
        check(sameAffine<G>(r, expected), path + ": " + v["Name"].get<std::string>());
    }
}

template <typename G>
void eipMsm(const std::string &path)
{
    typename G::CurveT &c = G::curve();
    const size_t pairBytes = G::eipPointBytes + 32;
    for (const auto &v : readVectors(path)) {
        auto in = fromHex(v["Input"]);
        auto expectedBytes = fromHex(v["Expected"]);
        const size_t n = in.size() / pairBytes;

        std::vector<typename G::CurveT::PointAffine> bases(n);
        std::vector<uint8_t> scalars(32 * n);
        for (size_t i = 0; i < n; i++) {
            G::decodeEip(bases[i], in.data() + i * pairBytes);
            eipScalarToLittleEndian(&scalars[32 * i], in.data() + i * pairBytes + G::eipPointBytes);
        }
        typename G::CurveT::PointAffine expected;
        G::decodeEip(expected, expectedBytes.data());

        typename G::CurveT::Point r;
        c.multiMulByScalarMSM(r, bases.data(), scalars.data(), 32, n);
        check(sameAffine<G>(r, expected),
              path + ": " + v["Name"].get<std::string>() + " (" + std::to_string(n) + " pairs)");
    }
}

// k*G for k = 0..999: checks the running sum, scalar multiplication by k, and
// an MSM over all 999 non-zero points against (sum s_k * k) * G.
template <typename G>
void zkcryptoMultiples(const std::string &path)
{
    typename G::CurveT &c = G::curve();
    std::vector<uint8_t> bytes = readFile(path);
    const size_t count = bytes.size() / G::zkcryptoPointBytes;
    check(count == 1000, path + ": expected 1000 points, found " + std::to_string(count));

    std::vector<typename G::CurveT::PointAffine> points(count);
    for (size_t k = 0; k < count; k++) {
        G::decodeZkcrypto(points[k], bytes.data() + k * G::zkcryptoPointBytes);
    }

    typename G::CurveT::Point sum, byScalar;
    c.copy(sum, c.zero());
    for (size_t k = 0; k < count; k++) {
        check(sameAffine<G>(sum, points[k]),
              std::string(G::name()) + " running sum " + std::to_string(k) + "*G");

        uint8_t scalar[32] = {0};
        scalar[0] = (uint8_t)(k & 0xff);
        scalar[1] = (uint8_t)(k >> 8);
        c.mulByScalar(byScalar, c.one(), scalar, 32);
        check(sameAffine<G>(byScalar, points[k]),
              std::string(G::name()) + " mulByScalar " + std::to_string(k) + "*G");

        c.add(sum, sum, c.one());
    }

    // MSM over the vectors' points with full-width pseudo-random scalars.
    gmp_randstate_t rnd;
    gmp_randinit_default(rnd);
    gmp_randseed_ui(rnd, 381);
    mpz_t r, s, acc, term;
    mpz_init_set_str(r, "52435875175126190479447740508185965837690552500527637822603658699938581184513", 10);
    mpz_inits(s, acc, term, NULL);

    const size_t n = count - 1;
    std::vector<uint8_t> scalars(32 * n, 0);
    for (size_t i = 0; i < n; i++) {
        mpz_urandomm(s, rnd, r);
        mpz_export(&scalars[32 * i], NULL, -1, 1, -1, 0, s);
        mpz_mul_ui(term, s, (unsigned long)(i + 1));
        mpz_add(acc, acc, term);
    }
    mpz_mod(acc, acc, r);
    uint8_t accScalar[32] = {0};
    mpz_export(accScalar, NULL, -1, 1, -1, 0, acc);

    typename G::CurveT::Point msm, expected;
    c.multiMulByScalarMSM(msm, &points[1], scalars.data(), 32, n);
    c.mulByScalar(expected, c.one(), accScalar, 32);
    typename G::CurveT::PointAffine expectedAffine;
    c.copy(expectedAffine, expected);
    check(sameAffine<G>(msm, expectedAffine),
          std::string(G::name()) + " MSM over 999 multiples of G");

    mpz_clears(r, s, acc, term, NULL);
    gmp_randclear(rnd);
}

typedef Groth16::Verifier<Bls12381::Engine> Verifier;

// EIP-2537 pairing input: pairs of a G1 point (128 bytes) and a G2 point
// (256 bytes).
void decodePairs(const std::vector<uint8_t> &in,
                 std::vector<G1::CurveT::PointAffine> &g1,
                 std::vector<G2::CurveT::PointAffine> &g2)
{
    const size_t pairBytes = G1::eipPointBytes + G2::eipPointBytes;
    const size_t n = in.size() / pairBytes;
    g1.resize(n);
    g2.resize(n);
    for (size_t i = 0; i < n; i++) {
        G1::decodeEip(g1[i], in.data() + i * pairBytes);
        G2::decodeEip(g2[i], in.data() + i * pairBytes + G1::eipPointBytes);
    }
}

void eipPairing(const std::string &path)
{
    Verifier verifier;
    for (const auto &v : readVectors(path)) {
        const std::string name = path + ": " + v["Name"].get<std::string>();
        std::vector<G1::CurveT::PointAffine> g1Affine;
        std::vector<G2::CurveT::PointAffine> g2Affine;
        decodePairs(fromHex(v["Input"]), g1Affine, g2Affine);
        const bool expected = fromHex(v["Expected"]).back() == 1;

        std::vector<G1::CurveT::Point> g1(g1Affine.size());
        std::vector<G2::CurveT::Point> g2(g2Affine.size());
        for (size_t i = 0; i < g1.size(); i++) {
            check(verifier.isValid(g1Affine[i]), name + ": G1 point " + std::to_string(i) + " is valid");
            check(verifier.isValid(g2Affine[i]), name + ": G2 point " + std::to_string(i) + " is valid");
            G1::curve().copy(g1[i], g1Affine[i]);
            G2::curve().copy(g2[i], g2Affine[i]);
        }
        check(verifier.pairingCheck(g1, g2) == expected, name);
    }
}

// The cases with a point off the curve or outside the prime-order subgroup.
// The others are byte-encoding errors, which JSON proofs cannot have.
void eipPairingInvalidPoints(const std::string &path)
{
    Verifier verifier;
    int cases = 0;
    for (const auto &v : readVectors(path)) {
        const std::string error = v["ExpectedError"];
        if (error.find("not on curve") == std::string::npos &&
            error.find("subgroup") == std::string::npos) {
            continue;
        }
        cases++;
        std::vector<G1::CurveT::PointAffine> g1;
        std::vector<G2::CurveT::PointAffine> g2;
        decodePairs(fromHex(v["Input"]), g1, g2);

        bool rejected = false;
        for (size_t i = 0; i < g1.size(); i++) {
            rejected = rejected || !verifier.isValid(g1[i]) || !verifier.isValid(g2[i]);
        }
        check(rejected, path + ": " + v["Name"].get<std::string>() + " (" + error + ")");
    }
    check(cases == 14, path + ": expected 14 invalid-point cases, found " + std::to_string(cases));
}

}  // namespace

int main(int argc, char **argv)
{
    if (argc != 2) {
        std::cerr << "usage: " << argv[0] << " <testdata/bls12381/vectors>" << std::endl;
        return 2;
    }
    const std::string dir = argv[1];

    try {
        eipAdd<G1>(dir + "/eip2537/add_G1_bls.json");
        eipAdd<G2>(dir + "/eip2537/add_G2_bls.json");
        eipMul<G1>(dir + "/eip2537/mul_G1_bls.json");
        eipMul<G2>(dir + "/eip2537/mul_G2_bls.json");
        eipMsm<G1>(dir + "/eip2537/msm_G1_bls.json");
        eipMsm<G2>(dir + "/eip2537/msm_G2_bls.json");
        zkcryptoMultiples<G1>(dir + "/zkcrypto/g1_uncompressed_valid_test_vectors.dat");
        zkcryptoMultiples<G2>(dir + "/zkcrypto/g2_uncompressed_valid_test_vectors.dat");
        eipPairing(dir + "/eip2537/pairing_check_bls.json");
        eipPairingInvalidPoints(dir + "/eip2537/fail-pairing_check_bls.json");

    } catch (const std::exception &e) {
        std::cerr << "ERROR: " << e.what() << std::endl;
        return 2;
    }

    std::cout << g_checks - g_failures << "/" << g_checks << " BLS12-381 vector checks passed" << std::endl;
    return g_failures == 0 ? 0 : 1;
}
