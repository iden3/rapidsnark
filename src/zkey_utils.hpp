#ifndef ZKEY_UTILS_H
#define ZKEY_UTILS_H

#include <gmp.h>
#include <memory>

#include "binfile_utils.hpp"

namespace ZKeyUtils {

    class Header {


    public:
        u_int32_t n8q;
        mpz_t qPrime;
        u_int32_t n8r;
        mpz_t rPrime;

        u_int32_t nVars;
        u_int32_t nPublic;
        u_int32_t domainSize;
        u_int64_t nCoefs;

        void *vk_alpha1;
        void *vk_beta1;
        void *vk_beta2;
        void *vk_gamma2;
        void *vk_delta1;
        void *vk_delta2;

        Header();
        ~Header();
    };

    std::unique_ptr<Header> loadHeader(BinFileUtils::BinFile *f);

    // The protocols a zkey can be for: the number in its first section.
    const u_int32_t PROTOCOL_GROTH16 = 1;
    const u_int32_t PROTOCOL_PLONK   = 2;
    const u_int32_t PROTOCOL_FFLONK  = 10;

    u_int32_t protocolId(BinFileUtils::BinFile *f);

    // Header of a PLONK zkey, as snarkjs writes it. The pointers lead into
    // the file: field elements and points are in Montgomery form.
    class PlonkHeader {
    public:
        u_int32_t n8q;
        mpz_t qPrime;
        u_int32_t n8r;
        mpz_t rPrime;

        u_int32_t nVars;
        u_int32_t nPublic;
        u_int32_t domainSize;
        u_int32_t nAdditions;
        u_int32_t nConstraints;

        void *k1;
        void *k2;

        void *Qm;
        void *Ql;
        void *Qr;
        void *Qo;
        void *Qc;
        void *S1;
        void *S2;
        void *S3;
        void *X_2;

        PlonkHeader();
        ~PlonkHeader();
    };

    // Sections of a PLONK zkey.
    const u_int32_t PLONK_ADDITIONS_SECTION = 3;
    const u_int32_t PLONK_A_MAP_SECTION     = 4;
    const u_int32_t PLONK_B_MAP_SECTION     = 5;
    const u_int32_t PLONK_C_MAP_SECTION     = 6;
    const u_int32_t PLONK_QM_SECTION        = 7;
    const u_int32_t PLONK_QL_SECTION        = 8;
    const u_int32_t PLONK_QR_SECTION        = 9;
    const u_int32_t PLONK_QO_SECTION        = 10;
    const u_int32_t PLONK_QC_SECTION        = 11;
    const u_int32_t PLONK_SIGMA_SECTION     = 12;
    const u_int32_t PLONK_LAGRANGE_SECTION  = 13;
    const u_int32_t PLONK_PTAU_SECTION      = 14;

    // Reads the header and checks that every section has the size the header
    // implies, so that a prover can read them without further checks.
    std::unique_ptr<PlonkHeader> loadPlonkHeader(BinFileUtils::BinFile *f);

    // Header of an FFLONK zkey, as snarkjs writes it. The pointers lead into
    // the file: field elements and points are in Montgomery form.
    class FflonkHeader {
    public:
        u_int32_t n8q;
        mpz_t qPrime;
        u_int32_t n8r;
        mpz_t rPrime;

        u_int32_t nVars;
        u_int32_t nPublic;
        u_int32_t domainSize;
        u_int32_t nAdditions;
        u_int32_t nConstraints;

        void *k1;
        void *k2;

        // Roots of unity of order 3, 4 and 8, and a cube root of the
        // generator of the domain.
        void *w3;
        void *w4;
        void *w8;
        void *wr;

        void *X_2;
        void *C0;

        FflonkHeader();
        ~FflonkHeader();
    };

    // Sections of an FFLONK zkey.
    const u_int32_t FFLONK_ADDITIONS_SECTION = 3;
    const u_int32_t FFLONK_A_MAP_SECTION     = 4;
    const u_int32_t FFLONK_B_MAP_SECTION     = 5;
    const u_int32_t FFLONK_C_MAP_SECTION     = 6;
    const u_int32_t FFLONK_QL_SECTION        = 7;
    const u_int32_t FFLONK_QR_SECTION        = 8;
    const u_int32_t FFLONK_QM_SECTION        = 9;
    const u_int32_t FFLONK_QO_SECTION        = 10;
    const u_int32_t FFLONK_QC_SECTION        = 11;
    const u_int32_t FFLONK_SIGMA1_SECTION    = 12;
    const u_int32_t FFLONK_SIGMA2_SECTION    = 13;
    const u_int32_t FFLONK_SIGMA3_SECTION    = 14;
    const u_int32_t FFLONK_LAGRANGE_SECTION  = 15;
    const u_int32_t FFLONK_PTAU_SECTION      = 16;
    const u_int32_t FFLONK_C0_SECTION        = 17;

    // As loadPlonkHeader.
    std::unique_ptr<FflonkHeader> loadFflonkHeader(BinFileUtils::BinFile *f);
}

#endif // ZKEY_UTILS_H
