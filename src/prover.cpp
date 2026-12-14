#include <gmp.h>
#include <string>
#include <cstring>
#include <cstdarg>
#include <stdexcept>
#ifndef RAPIDSNARK_NO_BN254
#include <alt_bn128.hpp>
#endif
#ifndef RAPIDSNARK_NO_BLS12_381
#include <bls12_381.hpp>
#endif
#include <nlohmann/json.hpp>
#include "prover.h"
#include "groth16.hpp"
#include "plonk.hpp"
#include "fflonk.hpp"
#include "blinding.hpp"
#include "zkey_utils.hpp"
#include "wtns_utils.hpp"
#include "binfile_utils.hpp"
#include "fileloader.hpp"

using json = nlohmann::json;


class InvalidWitnessLengthException : public std::invalid_argument
{
public:
    explicit InvalidWitnessLengthException(const std::string &msg)
        : std::invalid_argument(msg) {}
};

static void
CopyError(
    char                 *error_msg,
    size_t                error_msg_maxsize,
    const std::exception &e)
{
    if (!error_msg || error_msg_maxsize == 0) return;
    std::snprintf(error_msg, error_msg_maxsize, "%s", e.what());
}

static void
CopyErrorFmt(
    char               *error_msg,
    unsigned long long  error_msg_maxsize,
    const char         *format,
    ...) __attribute__((format(printf, 3, 4)));

static void
CopyErrorFmt(
    char               *error_msg,
    unsigned long long  error_msg_maxsize,
    const char         *format,
    ...)
{
    if (!error_msg || error_msg_maxsize == 0) return;

    va_list args;
    va_start(args, format);
    std::vsnprintf(error_msg, error_msg_maxsize, format, args);
    va_end(args);
}

// Large enough for a Groth16 proof on any supported curve. The longest proof
// JSON is 712 bytes on BN254 and 1016 bytes on BLS12-381 (null terminator
// included).
static unsigned long long
ProofBufferMinSize()
{
    return 1120;
}

// Large enough for a PLONK proof: nine points of G1 and six scalars, in
// decimal, with their names, and the names of the protocol and the curve.
// The arguments are the most decimal digits an element of each field takes.
static unsigned long long
PlonkProofBufferMinSize(unsigned long long qDigits, unsigned long long rDigits)
{
    const unsigned long long point  = 2 * (qDigits + 3) + 20;   // "Wxiw":["x","y","1"],
    const unsigned long long scalar = rDigits + 16;             // "eval_zw":"x",

    return 9 * point + 6 * scalar + 64;
}

// Large enough for an FFLONK proof: four points of G1 and sixteen scalars.
static unsigned long long
FflonkProofBufferMinSize(unsigned long long qDigits, unsigned long long rDigits)
{
    const unsigned long long point  = 2 * (qDigits + 3) + 20;   // "C1":["x","y","1"],
    const unsigned long long scalar = rDigits + 16;             // "t1w":"x",

    // The rest: "polynomials", "evaluations", "protocol" and "curve".
    return 4 * point + 16 * scalar + 128;
}

// Public signals are scalar field elements: at most 77 decimal digits on
// both BN254 and BLS12-381.
static unsigned long long
PublicBufferMinSize(unsigned long long count)
{
    return count * 82 + 4;
}

enum class CurveId { Bn254, Bls12381 };

struct CurvePrimes {
    CurveId     id;
    const char *q;
    const char *r;
};

// Every curve rapidsnark knows, including any left out of this build, so a
// zkey for one of those is reported as such rather than as unknown.
static const CurvePrimes KnownCurves[] = {
    { CurveId::Bn254,
      "21888242871839275222246405745257275088696311157297823662689037894645226208583",
      "21888242871839275222246405745257275088548364400416034343698204186575808495617" },
    { CurveId::Bls12381,
      "4002409555221667393417789825735904156556882819939007885332058136124031650490837864442687629129015664037894272559787",
      "52435875175126190479447740508185965837690552500527637822603658699938581184513" },
};

static bool
PrimeEquals(mpz_srcptr prime, const char *decimal)
{
    mpz_t expected;
    mpz_init_set_str(expected, decimal, 10);

    const bool equal = (mpz_cmp(prime, expected) == 0);

    mpz_clear(expected);

    return equal;
}

// The curve of a zkey, from the two primes in its header.
static CurveId
CurveOfPrimes(mpz_srcptr qPrime, mpz_srcptr rPrime)
{
    for (const auto &curve : KnownCurves) {
        if (PrimeEquals(qPrime, curve.q) && PrimeEquals(rPrime, curve.r)) {
            return curve.id;
        }
    }

    throw std::invalid_argument("zkey curve not supported");
}

// What the size functions need to know of a zkey, whatever its protocol.
struct ZkeyInfo {
    u_int32_t          protocol;
    u_int32_t          nPublic;
    unsigned long long qDigits;
    unsigned long long rDigits;
};

[[noreturn]] static void
ThrowProtocolNotSupported(u_int32_t protocol)
{
    throw std::invalid_argument("zkey protocol not supported: " + std::to_string(protocol));
}

static ZkeyInfo
ReadZkeyInfo(BinFileUtils::BinFile &zkey)
{
    ZkeyInfo info;

    info.protocol = ZKeyUtils::protocolId(&zkey);

    // A zkey on an unknown curve is refused here as well. mpz_sizeinbase
    // gives the number of digits or one more.
    switch (info.protocol) {
    case ZKeyUtils::PROTOCOL_GROTH16: {
        auto header = ZKeyUtils::loadHeader(&zkey);
        CurveOfPrimes(header->qPrime, header->rPrime);
        info.nPublic = header->nPublic;
        info.qDigits = mpz_sizeinbase(header->qPrime, 10);
        info.rDigits = mpz_sizeinbase(header->rPrime, 10);
        break;
    }
    case ZKeyUtils::PROTOCOL_PLONK: {
        auto header = ZKeyUtils::loadPlonkHeader(&zkey);
        CurveOfPrimes(header->qPrime, header->rPrime);
        info.nPublic = header->nPublic;
        info.qDigits = mpz_sizeinbase(header->qPrime, 10);
        info.rDigits = mpz_sizeinbase(header->rPrime, 10);
        break;
    }
    case ZKeyUtils::PROTOCOL_FFLONK: {
        auto header = ZKeyUtils::loadFflonkHeader(&zkey);
        CurveOfPrimes(header->qPrime, header->rPrime);
        info.nPublic = header->nPublic;
        info.qDigits = mpz_sizeinbase(header->qPrime, 10);
        info.rDigits = mpz_sizeinbase(header->rPrime, 10);
        break;
    }
    default:
        ThrowProtocolNotSupported(info.protocol);
    }

    return info;
}

static unsigned long long
ProofBufferMinSize(const ZkeyInfo &info)
{
    if (info.protocol == ZKeyUtils::PROTOCOL_PLONK) {
        return PlonkProofBufferMinSize(info.qDigits, info.rDigits);
    }
    if (info.protocol == ZKeyUtils::PROTOCOL_FFLONK) {
        return FflonkProofBufferMinSize(info.qDigits, info.rDigits);
    }
    return ProofBufferMinSize();
}

template <typename Engine>
static std::string
BuildPublicString(const typename Engine::FrElement *wtnsData, uint32_t nPublic)
{
    // An empty list when there are no public signals, as snarkjs writes.
    json jsonPublic = json::array();
    typename Engine::FrElement aux;
    for (u_int32_t i=1; i<= nPublic; i++) {
        Engine::engine.fr.toMontgomery(aux, wtnsData[i]);
        jsonPublic.push_back(Engine::engine.fr.toString(aux));
    }

    return jsonPublic.dump();
}

// Which zkeys a function of the C API takes: the groth16_* functions take
// Groth16 zkeys only, as they always did.
enum class Accept { Groth16Only, AnyProtocol };

// Handle behind the void* the C API hands out, whatever the protocol and the
// curve of its zkey.
class ProverHandle
{
public:
    virtual ~ProverHandle() {}

    virtual void prove(const void         *wtns_buffer,
                       unsigned long long  wtns_size,
                       std::string        &stringProof,
                       std::string        &stringPublic) = 0;

    // The prover reads from the zkey for as long as it lives, and takes the
    // file with it so that it lives as long.
    static ProverHandle *create(std::unique_ptr<BinFileUtils::BinFile> zkey, Accept accept);
};

// The witness of a proof: checked against the zkey, and not in Montgomery form.
template <typename Engine>
static const typename Engine::FrElement *
WitnessData(BinFileUtils::BinFile &wtns, u_int32_t nWitness, mpz_srcptr rPrime)
{
    auto wtnsHeader = WtnsUtils::loadHeader(&wtns);

    if (nWitness != wtnsHeader->nVars) {
        throw InvalidWitnessLengthException("Invalid witness length. Circuit: "
                                    + std::to_string(nWitness)
                                    + ", witness: "
                                    + std::to_string(wtnsHeader->nVars));
    }

    if (mpz_cmp(wtnsHeader->prime, rPrime) != 0) {
        throw std::invalid_argument("different wtns curve");
    }

    if (wtns.getSectionSize(2) != (u_int64_t)nWitness * wtnsHeader->n8) {
        throw std::invalid_argument("Invalid witness file: it does not hold "
                                    + std::to_string(nWitness) + " values");
    }

    return (const typename Engine::FrElement *)wtns.getSectionData(2);
}

template <typename Engine>
class Groth16ProverForCurve : public ProverHandle
{
    std::unique_ptr<BinFileUtils::BinFile> zkey;
    std::unique_ptr<ZKeyUtils::Header> zkeyHeader;
    std::unique_ptr<Groth16::Prover<Engine>> prover;

public:
    Groth16ProverForCurve(std::unique_ptr<BinFileUtils::BinFile> zkeyFile,
                          std::unique_ptr<ZKeyUtils::Header>     header)

        : zkey(std::move(zkeyFile)),
          zkeyHeader(std::move(header))
    {
        prover = Groth16::makeProver<Engine>(
            zkeyHeader->nVars,
            zkeyHeader->nPublic,
            zkeyHeader->domainSize,
            zkeyHeader->nCoefs,
            zkeyHeader->vk_alpha1,
            zkeyHeader->vk_beta1,
            zkeyHeader->vk_beta2,
            zkeyHeader->vk_delta1,
            zkeyHeader->vk_delta2,
            zkey->getSectionData(4),    // Coefs
            zkey->getSectionData(5),    // pointsA
            zkey->getSectionData(6),    // pointsB1
            zkey->getSectionData(7),    // pointsB2
            zkey->getSectionData(8),    // pointsC
            zkey->getSectionData(9)     // pointsH1
        );
    }

    void prove(const void         *wtns_buffer,
               unsigned long long  wtns_size,
               std::string        &stringProof,
               std::string        &stringPublic) override
    {
        BinFileUtils::BinFile wtns(wtns_buffer, wtns_size, "wtns", 2);
        auto *wtnsData = WitnessData<Engine>(wtns, zkeyHeader->nVars, zkeyHeader->rPrime);

        // The prover does not write to the witness.
        auto proof = prover->prove(const_cast<typename Engine::FrElement *>(wtnsData));

        stringProof = proof->toJson().dump();
        stringPublic = BuildPublicString<Engine>(wtnsData, zkeyHeader->nPublic);
    }
};

template <typename Engine>
class PlonkProverForCurve : public ProverHandle
{
    std::unique_ptr<BinFileUtils::BinFile> zkey;
    std::unique_ptr<ZKeyUtils::PlonkHeader> zkeyHeader;
    std::unique_ptr<Plonk::Prover<Engine>> prover;

public:
    PlonkProverForCurve(std::unique_ptr<BinFileUtils::BinFile>  zkeyFile,
                        std::unique_ptr<ZKeyUtils::PlonkHeader> header)

        : zkey(std::move(zkeyFile)),
          zkeyHeader(std::move(header)),
          prover(new Plonk::Prover<Engine>(Engine::engine, *zkeyHeader, *zkey))
    {
    }

    void prove(const void         *wtns_buffer,
               unsigned long long  wtns_size,
               std::string        &stringProof,
               std::string        &stringPublic) override
    {
        BinFileUtils::BinFile wtns(wtns_buffer, wtns_size, "wtns", 2);
        auto *wtnsData = WitnessData<Engine>(wtns, prover->witnessSize(), zkeyHeader->rPrime);

        RandomBlinding<Engine> blinding(Engine::engine);
        std::unique_ptr<Plonk::Proof<Engine>> proof;

        // Unlike in Groth16, a witness that does not satisfy the circuit
        // stops the prover: there is no proof to give.
        try {
            proof = prover->prove(wtnsData, blinding);
        } catch (const std::runtime_error &e) {
            throw std::runtime_error(std::string("The witness does not satisfy the circuit: ") + e.what());
        }

        stringProof = proof->toJson().dump();
        stringPublic = BuildPublicString<Engine>(wtnsData, zkeyHeader->nPublic);
    }
};

template <typename Engine>
class FflonkProverForCurve : public ProverHandle
{
    std::unique_ptr<BinFileUtils::BinFile> zkey;
    std::unique_ptr<ZKeyUtils::FflonkHeader> zkeyHeader;
    std::unique_ptr<Fflonk::Prover<Engine>> prover;

public:
    FflonkProverForCurve(std::unique_ptr<BinFileUtils::BinFile>   zkeyFile,
                         std::unique_ptr<ZKeyUtils::FflonkHeader> header)

        : zkey(std::move(zkeyFile)),
          zkeyHeader(std::move(header)),
          prover(new Fflonk::Prover<Engine>(Engine::engine, *zkeyHeader, *zkey))
    {
    }

    void prove(const void         *wtns_buffer,
               unsigned long long  wtns_size,
               std::string        &stringProof,
               std::string        &stringPublic) override
    {
        BinFileUtils::BinFile wtns(wtns_buffer, wtns_size, "wtns", 2);
        auto *wtnsData = WitnessData<Engine>(wtns, prover->witnessSize(), zkeyHeader->rPrime);

        RandomBlinding<Engine> blinding(Engine::engine);
        std::unique_ptr<Fflonk::Proof<Engine>> proof;

        // As in PLONK, a witness that does not satisfy the circuit stops the
        // prover.
        try {
            proof = prover->prove(wtnsData, blinding);
        } catch (const std::runtime_error &e) {
            throw std::runtime_error(std::string("The witness does not satisfy the circuit: ") + e.what());
        }

        stringProof = proof->toJson().dump();
        stringPublic = BuildPublicString<Engine>(wtnsData, zkeyHeader->nPublic);
    }
};

// The prover of a protocol, for the curve of the zkey.
template <template <typename> class ProverForCurve, typename Header>
static ProverHandle *
CreateForCurve(std::unique_ptr<BinFileUtils::BinFile> zkey, std::unique_ptr<Header> header)
{
    switch (CurveOfPrimes(header->qPrime, header->rPrime)) {
    case CurveId::Bn254:
#ifndef RAPIDSNARK_NO_BN254
        return new ProverForCurve<AltBn128::Engine>(std::move(zkey), std::move(header));
#else
        throw std::invalid_argument("zkey curve BN254 is not supported: rapidsnark was built with USE_BN254=OFF");
#endif
    case CurveId::Bls12381:
#ifndef RAPIDSNARK_NO_BLS12_381
        return new ProverForCurve<Bls12381::Engine>(std::move(zkey), std::move(header));
#else
        throw std::invalid_argument("zkey curve BLS12-381 is not supported: rapidsnark was built with USE_BLS12_381=OFF");
#endif
    }

    throw std::invalid_argument("zkey curve not supported");
}

ProverHandle *
ProverHandle::create(std::unique_ptr<BinFileUtils::BinFile> zkey, Accept accept)
{
    const u_int32_t protocol = ZKeyUtils::protocolId(zkey.get());

    if (protocol == ZKeyUtils::PROTOCOL_GROTH16 || accept == Accept::Groth16Only) {
        // Refuses any other protocol.
        std::unique_ptr<ZKeyUtils::Header> header = ZKeyUtils::loadHeader(zkey.get());

        return CreateForCurve<Groth16ProverForCurve, ZKeyUtils::Header>(std::move(zkey), std::move(header));
    }

    if (protocol == ZKeyUtils::PROTOCOL_PLONK) {
        std::unique_ptr<ZKeyUtils::PlonkHeader> header = ZKeyUtils::loadPlonkHeader(zkey.get());

        return CreateForCurve<PlonkProverForCurve, ZKeyUtils::PlonkHeader>(std::move(zkey), std::move(header));
    }

    if (protocol == ZKeyUtils::PROTOCOL_FFLONK) {
        std::unique_ptr<ZKeyUtils::FflonkHeader> header = ZKeyUtils::loadFflonkHeader(zkey.get());

        return CreateForCurve<FflonkProverForCurve, ZKeyUtils::FflonkHeader>(std::move(zkey), std::move(header));
    }

    ThrowProtocolNotSupported(protocol);
}

// The functions of the C API come in two sets that differ in the zkeys they
// take: groth16_* for Groth16 only, rapidsnark_* for any protocol. Both are
// thin wrappers of the functions below.

template <typename Body>
static int
Guarded(char *error_msg, unsigned long long error_msg_maxsize, Body body)
{
    try {
        body();

    } catch (InvalidWitnessLengthException& e) {
        CopyError(error_msg, error_msg_maxsize, e);
        return PROVER_INVALID_WITNESS_LENGTH;

    } catch (std::exception& e) {
        CopyError(error_msg, error_msg_maxsize, e);
        return PROVER_ERROR;

    } catch (std::exception *e) {
        CopyError(error_msg, error_msg_maxsize, *e);
        delete e;
        return PROVER_ERROR;

    } catch (...) {
        CopyErrorFmt(error_msg, error_msg_maxsize, "unknown error");
        return PROVER_ERROR;
    }

    return PROVER_OK;
}

static int
ProverCreate(
    void                **prover_object,
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    Accept               accept,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return Guarded(error_msg, error_msg_maxsize, [&] {
        if (prover_object == NULL) {
            throw std::invalid_argument("Null prover object");
        }

        if (zkey_buffer == NULL) {
            throw std::invalid_argument("Null zkey buffer");
        }

        std::unique_ptr<BinFileUtils::BinFile> zkey(
            new BinFileUtils::BinFile(zkey_buffer, zkey_size, "zkey", 1));

        *prover_object = ProverHandle::create(std::move(zkey), accept);
    });
}

static int
ProverCreateZkeyFile(
    void                **prover_object,
    const char          *zkey_file_path,
    Accept               accept,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return Guarded(error_msg, error_msg_maxsize, [&] {
        if (zkey_file_path == NULL) {
            throw std::invalid_argument("Null zkey file path");
        }

        // The file stays mapped for as long as the prover lives.
        auto zkey = BinFileUtils::openExisting(zkey_file_path, "zkey", 1);

        if (prover_object == NULL) {
            throw std::invalid_argument("Null prover object");
        }

        *prover_object = ProverHandle::create(std::move(zkey), accept);
    });
}

static int
ProverProve(
    void                *prover_object,
    const void          *wtns_buffer,
    unsigned long long   wtns_size,
    char                *proof_buffer,
    unsigned long long  *proof_size,
    char                *public_buffer,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    if (!prover_object) {
        CopyErrorFmt(error_msg, error_msg_maxsize, "Null prover object");
        return PROVER_ERROR;
    }

    if (!wtns_buffer) {
        CopyErrorFmt(error_msg, error_msg_maxsize, "Null witness buffer");
        return PROVER_ERROR;
    }

    if (!proof_buffer) {
        CopyErrorFmt(error_msg, error_msg_maxsize, "Null proof buffer");
        return PROVER_ERROR;
    }

    if (!proof_size) {
        CopyErrorFmt(error_msg, error_msg_maxsize, "Null proof size");
        return PROVER_ERROR;
    }

    if (!public_buffer) {
        CopyErrorFmt(error_msg, error_msg_maxsize, "Null public buffer");
        return PROVER_ERROR;
    }

    if (!public_size) {
        CopyErrorFmt(error_msg, error_msg_maxsize, "Null public size");
        return PROVER_ERROR;
    }

    auto prover = static_cast<ProverHandle*>(prover_object);

    std::string stringProof;
    std::string stringPublic;

    const int error = Guarded(error_msg, error_msg_maxsize, [&] {
        prover->prove(wtns_buffer, wtns_size, stringProof, stringPublic);
    });

    if (error != PROVER_OK) {
        return error;
    }

    // Check for overflow before adding 1 for null terminator
    if (stringProof.length() >= ULLONG_MAX || stringPublic.length() >= ULLONG_MAX) {
        CopyErrorFmt(error_msg, error_msg_maxsize, "Proof or public data too large");
        return PROVER_ERROR;
    }

    unsigned long long requiredProofSize = stringProof.length() + 1;
    unsigned long long requiredPublicSize = stringPublic.length() + 1;

    if (*proof_size < requiredProofSize || *public_size < requiredPublicSize) {
        unsigned long long origProofSize = *proof_size;
        unsigned long long origPublicSize = *public_size;
        *proof_size = requiredProofSize;
        *public_size = requiredPublicSize;

        CopyErrorFmt(error_msg, error_msg_maxsize,
            "Buffer insufficient for generated proof. Required - proof: %llu (provided: %llu), public: %llu (provided: %llu)",
            requiredProofSize, origProofSize, requiredPublicSize, origPublicSize);
        return PROVER_ERROR_SHORT_BUFFER;
    }

    std::memcpy(proof_buffer, stringProof.c_str(), stringProof.length());
    proof_buffer[stringProof.length()] = '\0';
    *proof_size = stringProof.length();

    std::memcpy(public_buffer, stringPublic.c_str(), stringPublic.length());
    public_buffer[stringPublic.length()] = '\0';
    *public_size = stringPublic.length();

    return PROVER_OK;
}

static void
ProverDestroy(void *prover_object)
{
    if (prover_object != NULL) {
        delete static_cast<ProverHandle*>(prover_object);
    }
}

// Creates a prover, makes one proof and destroys the prover.
static int
ProveOnce(
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    Accept               accept,
    const void          *wtns_buffer,
    unsigned long long   wtns_size,
    char                *proof_buffer,
    unsigned long long  *proof_size,
    char                *public_buffer,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    void *prover = NULL;

    int error = ProverCreate(
                    &prover,
                    zkey_buffer,
                    zkey_size,
                    accept,
                    error_msg,
                    error_msg_maxsize);

    if (error != PROVER_OK) {
        return error;
    }

    error = ProverProve(
                    prover,
                    wtns_buffer,
                    wtns_size,
                    proof_buffer,
                    proof_size,
                    public_buffer,
                    public_size,
                    error_msg,
                    error_msg_maxsize);

    ProverDestroy(prover);

    return error;
}

static int
ProveOnceZkeyFile(
    const char          *zkey_file_path,
    Accept               accept,
    const void          *wtns_buffer,
    unsigned long long   wtns_size,
    char                *proof_buffer,
    unsigned long long  *proof_size,
    char                *public_buffer,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    BinFileUtils::FileLoader fileLoader;

    try {
        fileLoader.load(zkey_file_path);

    } catch (std::exception& e) {
        CopyError(error_msg, error_msg_maxsize, e);
        return PROVER_ERROR;
    }

    return ProveOnce(
            fileLoader.dataBuffer(),
            fileLoader.dataSize(),
            accept,
            wtns_buffer,
            wtns_size,
            proof_buffer,
            proof_size,
            public_buffer,
            public_size,
            error_msg,
            error_msg_maxsize);
}

//
// Groth16 only
//

int
groth16_public_size_for_zkey_buf(
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return Guarded(error_msg, error_msg_maxsize, [&] {
        BinFileUtils::BinFile zkey(zkey_buffer, zkey_size, "zkey", 1);
        auto zkeyHeader = ZKeyUtils::loadHeader(&zkey);

        *public_size = PublicBufferMinSize(zkeyHeader->nPublic);
    });
}

int
groth16_public_size_for_zkey_file(
    const char          *zkey_fname,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return Guarded(error_msg, error_msg_maxsize, [&] {
        auto zkey = BinFileUtils::openExisting(zkey_fname, "zkey", 1);
        auto zkeyHeader = ZKeyUtils::loadHeader(zkey.get());

        *public_size = PublicBufferMinSize(zkeyHeader->nPublic);
    });
}

void
groth16_proof_size(
    unsigned long long *proof_size)
{
    *proof_size = ProofBufferMinSize();
}

int
groth16_prover_create(
    void                **prover_object,
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return ProverCreate(prover_object, zkey_buffer, zkey_size, Accept::Groth16Only,
                        error_msg, error_msg_maxsize);
}

int
groth16_prover_create_zkey_file(
    void                **prover_object,
    const char          *zkey_file_path,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return ProverCreateZkeyFile(prover_object, zkey_file_path, Accept::Groth16Only,
                                error_msg, error_msg_maxsize);
}

int
groth16_prover_prove(
    void                *prover_object,
    const void          *wtns_buffer,
    unsigned long long   wtns_size,
    char                *proof_buffer,
    unsigned long long  *proof_size,
    char                *public_buffer,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return ProverProve(prover_object, wtns_buffer, wtns_size, proof_buffer, proof_size,
                       public_buffer, public_size, error_msg, error_msg_maxsize);
}

void
groth16_prover_destroy(void *prover_object)
{
    ProverDestroy(prover_object);
}

int
groth16_prover(
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    const void          *wtns_buffer,
    unsigned long long   wtns_size,
    char                *proof_buffer,
    unsigned long long  *proof_size,
    char                *public_buffer,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return ProveOnce(zkey_buffer, zkey_size, Accept::Groth16Only, wtns_buffer, wtns_size,
                     proof_buffer, proof_size, public_buffer, public_size,
                     error_msg, error_msg_maxsize);
}

int
groth16_prover_zkey_file(
    const char          *zkey_file_path,
    const void          *wtns_buffer,
    unsigned long long   wtns_size,
    char                *proof_buffer,
    unsigned long long  *proof_size,
    char                *public_buffer,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return ProveOnceZkeyFile(zkey_file_path, Accept::Groth16Only, wtns_buffer, wtns_size,
                             proof_buffer, proof_size, public_buffer, public_size,
                             error_msg, error_msg_maxsize);
}

//
// Any protocol
//

int
rapidsnark_public_size_for_zkey_buf(
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return Guarded(error_msg, error_msg_maxsize, [&] {
        BinFileUtils::BinFile zkey(zkey_buffer, zkey_size, "zkey", 1);

        *public_size = PublicBufferMinSize(ReadZkeyInfo(zkey).nPublic);
    });
}

int
rapidsnark_public_size_for_zkey_file(
    const char          *zkey_file_path,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return Guarded(error_msg, error_msg_maxsize, [&] {
        auto zkey = BinFileUtils::openExisting(zkey_file_path, "zkey", 1);

        *public_size = PublicBufferMinSize(ReadZkeyInfo(*zkey).nPublic);
    });
}

int
rapidsnark_proof_size_for_zkey_buf(
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    unsigned long long  *proof_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return Guarded(error_msg, error_msg_maxsize, [&] {
        BinFileUtils::BinFile zkey(zkey_buffer, zkey_size, "zkey", 1);

        *proof_size = ProofBufferMinSize(ReadZkeyInfo(zkey));
    });
}

int
rapidsnark_proof_size_for_zkey_file(
    const char          *zkey_file_path,
    unsigned long long  *proof_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return Guarded(error_msg, error_msg_maxsize, [&] {
        auto zkey = BinFileUtils::openExisting(zkey_file_path, "zkey", 1);

        *proof_size = ProofBufferMinSize(ReadZkeyInfo(*zkey));
    });
}

int
rapidsnark_prover_create(
    void                **prover_object,
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return ProverCreate(prover_object, zkey_buffer, zkey_size, Accept::AnyProtocol,
                        error_msg, error_msg_maxsize);
}

int
rapidsnark_prover_create_zkey_file(
    void                **prover_object,
    const char          *zkey_file_path,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return ProverCreateZkeyFile(prover_object, zkey_file_path, Accept::AnyProtocol,
                                error_msg, error_msg_maxsize);
}

int
rapidsnark_prover_prove(
    void                *prover_object,
    const void          *wtns_buffer,
    unsigned long long   wtns_size,
    char                *proof_buffer,
    unsigned long long  *proof_size,
    char                *public_buffer,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return ProverProve(prover_object, wtns_buffer, wtns_size, proof_buffer, proof_size,
                       public_buffer, public_size, error_msg, error_msg_maxsize);
}

void
rapidsnark_prover_destroy(void *prover_object)
{
    ProverDestroy(prover_object);
}

int
rapidsnark_prove(
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    const void          *wtns_buffer,
    unsigned long long   wtns_size,
    char                *proof_buffer,
    unsigned long long  *proof_size,
    char                *public_buffer,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return ProveOnce(zkey_buffer, zkey_size, Accept::AnyProtocol, wtns_buffer, wtns_size,
                     proof_buffer, proof_size, public_buffer, public_size,
                     error_msg, error_msg_maxsize);
}

int
rapidsnark_prove_zkey_file(
    const char          *zkey_file_path,
    const void          *wtns_buffer,
    unsigned long long   wtns_size,
    char                *proof_buffer,
    unsigned long long  *proof_size,
    char                *public_buffer,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize)
{
    return ProveOnceZkeyFile(zkey_file_path, Accept::AnyProtocol, wtns_buffer, wtns_size,
                             proof_buffer, proof_size, public_buffer, public_size,
                             error_msg, error_msg_maxsize);
}
