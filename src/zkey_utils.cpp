#include <stdexcept>
#include <string>

#include "zkey_utils.hpp"

namespace ZKeyUtils {


Header::Header() {
    mpz_init(qPrime);
    mpz_init(rPrime);
}

Header::~Header() {
    mpz_clear(qPrime);
    mpz_clear(rPrime);
}


std::unique_ptr<Header> loadHeader(BinFileUtils::BinFile *f) {

    std::unique_ptr<Header> h(new Header());

    f->startReadSection(1);
    uint32_t protocol = f->readU32LE();
    if (protocol != 1) {
        throw std::invalid_argument( "zkey file is not groth16" );
    }
    f->endReadSection();

    f->startReadSection(2);

    h->n8q = f->readU32LE();
    mpz_import(h->qPrime, h->n8q, -1, 1, -1, 0, f->read(h->n8q));

    h->n8r = f->readU32LE();
    mpz_import(h->rPrime, h->n8r , -1, 1, -1, 0, f->read(h->n8r));

    h->nVars = f->readU32LE();
    h->nPublic = f->readU32LE();
    h->domainSize = f->readU32LE();

    h->vk_alpha1 = f->read(h->n8q*2);
    h->vk_beta1 = f->read(h->n8q*2);
    h->vk_beta2 = f->read(h->n8q*4);
    f->read(h->n8q*4);  // vk_gamma2: the prover does not use it
    h->vk_delta1 = f->read(h->n8q*2);
    h->vk_delta2 = f->read(h->n8q*4);
    f->endReadSection();

    // The prover's transforms are of this size, and they take a power of two:
    // with any other size they run past their arrays, and with zero they
    // never end.
    if (h->domainSize == 0 || (h->domainSize & (h->domainSize - 1)) != 0) {
        throw std::invalid_argument("Invalid zkey file: the domain size is not a power of two");
    }

    h->nCoefs = f->getSectionSize(4) / (12 + h->n8r);

    return h;
}

u_int32_t protocolId(BinFileUtils::BinFile *f) {
    f->startReadSection(1);
    const u_int32_t protocol = f->readU32LE();
    f->endReadSection();

    return protocol;
}

PlonkHeader::PlonkHeader() {
    mpz_init(qPrime);
    mpz_init(rPrime);
}

PlonkHeader::~PlonkHeader() {
    mpz_clear(qPrime);
    mpz_clear(rPrime);
}

// Checks that a section holds a number of elements of a size. The product is
// not computed: with numbers taken from a file it could overflow.
static void checkSectionSize(BinFileUtils::BinFile *f, u_int32_t section, u_int64_t count, u_int64_t elementSize) {
    const u_int64_t size = f->getSectionSize(section);

    if (size % elementSize != 0 || size / elementSize != count) {
        throw std::invalid_argument("Invalid zkey file: section " + std::to_string(section)
                                    + " has " + std::to_string(size) + " bytes, expected "
                                    + std::to_string(count) + " elements of "
                                    + std::to_string(elementSize) + " bytes");
    }
}

std::unique_ptr<PlonkHeader> loadPlonkHeader(BinFileUtils::BinFile *f) {

    std::unique_ptr<PlonkHeader> h(new PlonkHeader());

    if (protocolId(f) != PROTOCOL_PLONK) {
        throw std::invalid_argument( "zkey file is not plonk" );
    }

    f->startReadSection(2);

    h->n8q = f->readU32LE();
    mpz_import(h->qPrime, h->n8q, -1, 1, -1, 0, f->read(h->n8q));

    h->n8r = f->readU32LE();
    mpz_import(h->rPrime, h->n8r , -1, 1, -1, 0, f->read(h->n8r));

    h->nVars = f->readU32LE();
    h->nPublic = f->readU32LE();
    h->domainSize = f->readU32LE();
    h->nAdditions = f->readU32LE();
    h->nConstraints = f->readU32LE();

    h->k1 = f->read(h->n8r);
    h->k2 = f->read(h->n8r);

    h->Qm = f->read(h->n8q*2);
    h->Ql = f->read(h->n8q*2);
    h->Qr = f->read(h->n8q*2);
    h->Qo = f->read(h->n8q*2);
    h->Qc = f->read(h->n8q*2);
    h->S1 = f->read(h->n8q*2);
    h->S2 = f->read(h->n8q*2);
    h->S3 = f->read(h->n8q*2);
    h->X_2 = f->read(h->n8q*4);

    f->endReadSection();

    const u_int64_t n = h->domainSize;

    // snarkjs makes no domain below 8 points, and the prover relies on it:
    // the quotient has 3n + 6 coefficients and is computed over 4n points.
    if (n < 8 || (n & (n - 1)) != 0) {
        throw std::invalid_argument("Invalid zkey file: the domain size is not a power of two of 8 or more");
    }
    if (h->nConstraints > n || h->nPublic > h->nConstraints || h->nAdditions > h->nVars) {
        throw std::invalid_argument("Invalid zkey file: inconsistent header");
    }
    if (h->n8r == 0 || h->n8q == 0) {
        throw std::invalid_argument("Invalid zkey file: inconsistent header");
    }

    const u_int64_t sFr = h->n8r;
    const u_int64_t sG1 = 2 * (u_int64_t)h->n8q;
    const u_int64_t nLagrange = h->nPublic > 0 ? h->nPublic : 1;

    // A polynomial is its n coefficients and its 4n values on the extended domain.
    const u_int64_t sPolynomial = 5 * n * sFr;

    checkSectionSize(f, PLONK_ADDITIONS_SECTION, h->nAdditions, 8 + 2 * sFr);
    checkSectionSize(f, PLONK_A_MAP_SECTION, h->nConstraints, 4);
    checkSectionSize(f, PLONK_B_MAP_SECTION, h->nConstraints, 4);
    checkSectionSize(f, PLONK_C_MAP_SECTION, h->nConstraints, 4);
    checkSectionSize(f, PLONK_QM_SECTION, 1, sPolynomial);
    checkSectionSize(f, PLONK_QL_SECTION, 1, sPolynomial);
    checkSectionSize(f, PLONK_QR_SECTION, 1, sPolynomial);
    checkSectionSize(f, PLONK_QO_SECTION, 1, sPolynomial);
    checkSectionSize(f, PLONK_QC_SECTION, 1, sPolynomial);
    checkSectionSize(f, PLONK_SIGMA_SECTION, 3, sPolynomial);
    checkSectionSize(f, PLONK_LAGRANGE_SECTION, nLagrange, sPolynomial);
    checkSectionSize(f, PLONK_PTAU_SECTION, n + 6, sG1);

    return h;
}

FflonkHeader::FflonkHeader() {
    mpz_init(qPrime);
    mpz_init(rPrime);
}

FflonkHeader::~FflonkHeader() {
    mpz_clear(qPrime);
    mpz_clear(rPrime);
}

std::unique_ptr<FflonkHeader> loadFflonkHeader(BinFileUtils::BinFile *f) {

    std::unique_ptr<FflonkHeader> h(new FflonkHeader());

    if (protocolId(f) != PROTOCOL_FFLONK) {
        throw std::invalid_argument( "zkey file is not fflonk" );
    }

    f->startReadSection(2);

    h->n8q = f->readU32LE();
    mpz_import(h->qPrime, h->n8q, -1, 1, -1, 0, f->read(h->n8q));

    h->n8r = f->readU32LE();
    mpz_import(h->rPrime, h->n8r , -1, 1, -1, 0, f->read(h->n8r));

    h->nVars = f->readU32LE();
    h->nPublic = f->readU32LE();
    h->domainSize = f->readU32LE();
    h->nAdditions = f->readU32LE();
    h->nConstraints = f->readU32LE();

    h->k1 = f->read(h->n8r);
    h->k2 = f->read(h->n8r);

    h->w3 = f->read(h->n8r);
    h->w4 = f->read(h->n8r);
    h->w8 = f->read(h->n8r);
    h->wr = f->read(h->n8r);

    h->X_2 = f->read(h->n8q*4);
    h->C0 = f->read(h->n8q*2);

    f->endReadSection();

    const u_int64_t n = h->domainSize;

    // snarkjs makes no domain below 8 points, and leaves two of them free:
    // the prover blinds the wire polynomials there.
    if (n < 8 || (n & (n - 1)) != 0) {
        throw std::invalid_argument("Invalid zkey file: the domain size is not a power of two of 8 or more");
    }
    if ((u_int64_t)h->nConstraints + 2 > n || h->nPublic > h->nConstraints || h->nAdditions > h->nVars) {
        throw std::invalid_argument("Invalid zkey file: inconsistent header");
    }
    if (h->n8r == 0 || h->n8q == 0) {
        throw std::invalid_argument("Invalid zkey file: inconsistent header");
    }

    const u_int64_t sFr = h->n8r;
    const u_int64_t sG1 = 2 * (u_int64_t)h->n8q;
    const u_int64_t nLagrange = h->nPublic > 0 ? h->nPublic : 1;

    // A polynomial is its n coefficients and its 4n values on the extended domain.
    const u_int64_t sPolynomial = 5 * n * sFr;

    checkSectionSize(f, FFLONK_ADDITIONS_SECTION, h->nAdditions, 8 + 2 * sFr);
    checkSectionSize(f, FFLONK_A_MAP_SECTION, h->nConstraints, 4);
    checkSectionSize(f, FFLONK_B_MAP_SECTION, h->nConstraints, 4);
    checkSectionSize(f, FFLONK_C_MAP_SECTION, h->nConstraints, 4);
    checkSectionSize(f, FFLONK_QL_SECTION, 1, sPolynomial);
    checkSectionSize(f, FFLONK_QR_SECTION, 1, sPolynomial);
    checkSectionSize(f, FFLONK_QM_SECTION, 1, sPolynomial);
    checkSectionSize(f, FFLONK_QO_SECTION, 1, sPolynomial);
    checkSectionSize(f, FFLONK_QC_SECTION, 1, sPolynomial);
    checkSectionSize(f, FFLONK_SIGMA1_SECTION, 1, sPolynomial);
    checkSectionSize(f, FFLONK_SIGMA2_SECTION, 1, sPolynomial);
    checkSectionSize(f, FFLONK_SIGMA3_SECTION, 1, sPolynomial);
    checkSectionSize(f, FFLONK_LAGRANGE_SECTION, nLagrange, sPolynomial);
    checkSectionSize(f, FFLONK_PTAU_SECTION, 9 * n + 18, sG1);
    checkSectionSize(f, FFLONK_C0_SECTION, 8 * n, sFr);

    return h;
}

} // namespace

