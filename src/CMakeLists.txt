link_libraries(${GMP_LIB})

add_definitions(${GMP_DEFINIONS})

if(USE_ASM)
    if(ARCH MATCHES "arm64")
            add_definitions(-DUSE_ASM -DARCH_ARM64)
    elseif(ARCH MATCHES "x86_64")
            add_definitions(-DUSE_ASM -DARCH_X86_64)
    endif()
endif()

if(DEFINED BITS_PER_CHUNK)
    add_definitions(-DMSM_BITS_PER_CHUNK=${BITS_PER_CHUNK})
endif()

# The sources build every curve unless told otherwise, so builds that do not
# go through this file keep both.
if(NOT USE_BN254)
    add_definitions(-DRAPIDSNARK_NO_BN254)
endif()
if(NOT USE_BLS12_381)
    add_definitions(-DRAPIDSNARK_NO_BLS12_381)
endif()

if(USE_ASM AND ARCH MATCHES "x86_64")

    if (CMAKE_HOST_SYSTEM_NAME MATCHES "Darwin" AND NOT TARGET_PLATFORM MATCHES "^android(_x86_64)?")
        set(NASM_FLAGS -fmacho64 --prefix _)
    else()
        set(NASM_FLAGS -felf64 -DPIC)
    endif()

    add_custom_command(OUTPUT ${CMAKE_SOURCE_DIR}/build/fq_asm.o
        COMMAND nasm ${NASM_FLAGS} fq.asm -o fq_asm.o
        DEPENDS ${CMAKE_SOURCE_DIR}/build/fq.asm
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/build)

    add_custom_command(OUTPUT ${CMAKE_SOURCE_DIR}/build/fr_asm.o
        COMMAND nasm ${NASM_FLAGS} fr.asm -o fr_asm.o
        DEPENDS ${CMAKE_SOURCE_DIR}/build/fr.asm
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/build)

    add_custom_command(OUTPUT ${CMAKE_SOURCE_DIR}/build/bls12381fq_asm.o
        COMMAND nasm ${NASM_FLAGS} bls12381fq.asm -o bls12381fq_asm.o
        DEPENDS ${CMAKE_SOURCE_DIR}/build/bls12381fq.asm
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/build)

    add_custom_command(OUTPUT ${CMAKE_SOURCE_DIR}/build/bls12381fr_asm.o
        COMMAND nasm ${NASM_FLAGS} bls12381fr.asm -o bls12381fr_asm.o
        DEPENDS ${CMAKE_SOURCE_DIR}/build/bls12381fr.asm
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/build)
endif()

if(USE_BN254)
    set(FR_SOURCES
        ../build/fr.hpp
        ../build/fr.cpp
        )

    if(USE_ASM)
        if(ARCH MATCHES "arm64")
            set(FR_SOURCES ${FR_SOURCES} ../build/fr_raw_arm64.s ../build/fr_generic.cpp)
        elseif(ARCH MATCHES "x86_64")
            set(FR_SOURCES ${FR_SOURCES} ../build/fr_asm.o)
        endif()
    else()
        set(FR_SOURCES ${FR_SOURCES} ../build/fr_generic.cpp ../build/fr_raw_generic.cpp)
    endif()

    add_library(fr STATIC ${FR_SOURCES})
    set_target_properties(fr PROPERTIES POSITION_INDEPENDENT_CODE ON)

    link_libraries(fr)

    set(FQ_SOURCES
        ../build/fq.hpp
        ../build/fq.cpp
        )

    if(USE_ASM)
        if(ARCH MATCHES "arm64")
            set(FQ_SOURCES ${FQ_SOURCES} ../build/fq_raw_arm64.s ../build/fq_generic.cpp)
        elseif(ARCH MATCHES "x86_64")
            set(FQ_SOURCES ${FQ_SOURCES} ../build/fq_asm.o)
        endif()
    else()
        set(FQ_SOURCES ${FQ_SOURCES} ../build/fq_raw_generic.cpp ../build/fq_generic.cpp)
    endif()

    add_library(fq STATIC ${FQ_SOURCES})
    set_target_properties(fq PROPERTIES POSITION_INDEPENDENT_CODE ON)

    link_libraries(fq)
endif()

# BLS12-381 base and scalar fields, generated with
# buildzqfield.js -n Bls12381Fq / -n Bls12381Fr.
if(USE_BLS12_381)
    foreach(BLS_FIELD bls12381fq bls12381fr)
        set(BLS_FIELD_SOURCES
            ../build/${BLS_FIELD}.hpp
            ../build/${BLS_FIELD}.cpp
            )

        if(USE_ASM)
            if(ARCH MATCHES "arm64")
                # The arm64 asm has no rawMSquare/rawToMontgomery; the raw generic
                # C++ provides them (with C++ linkage, so its other functions do not
                # clash with the asm). ffiasm's own arm64 tests link the same set.
                # BN254's fq/fr_generic.cpp carry these two as a hand edit instead.
                list(APPEND BLS_FIELD_SOURCES
                    ../build/${BLS_FIELD}_raw_arm64.s
                    ../build/${BLS_FIELD}_generic.cpp
                    ../build/${BLS_FIELD}_raw_generic.cpp)
            elseif(ARCH MATCHES "x86_64")
                list(APPEND BLS_FIELD_SOURCES ../build/${BLS_FIELD}_asm.o)
            endif()
        else()
            list(APPEND BLS_FIELD_SOURCES ../build/${BLS_FIELD}_raw_generic.cpp ../build/${BLS_FIELD}_generic.cpp)
        endif()

        add_library(${BLS_FIELD} STATIC ${BLS_FIELD_SOURCES})
        set_target_properties(${BLS_FIELD} PROPERTIES POSITION_INDEPENDENT_CODE ON)

        link_libraries(${BLS_FIELD})

        list(APPEND BLS12_381_FIELD_SOURCES ${BLS_FIELD_SOURCES})
    endforeach()
endif()


if(OpenMP_CXX_FOUND)
    add_definitions(-DUSE_OPENMP)
    add_compile_options(${OpenMP_CXX_FLAGS})
endif()

set(LIB_SOURCES
    binfile_utils.hpp
    binfile_utils.cpp
    zkey_utils.hpp
    zkey_utils.cpp
    wtns_utils.hpp
    wtns_utils.cpp
    logger.hpp
    logger.cpp
    fileloader.cpp
    fileloader.hpp
    prover.cpp
    prover.h
    keccak256.hpp
    keccak256.cpp
    verifier.cpp
    verifier.h
    ../depends/ffiasm/c/misc.cpp
    ../depends/ffiasm/c/naf.cpp
    ../depends/ffiasm/c/splitparstr.cpp
    )

if(USE_BN254)
    list(APPEND LIB_SOURCES ../depends/ffiasm/c/alt_bn128.cpp)
endif()
if(USE_BLS12_381)
    list(APPEND LIB_SOURCES ../depends/ffiasm/c/bls12_381.cpp)
endif()

if(USE_LOGGER)
    set(LIB_SOURCES ${LIB_SOURCES} logger.cpp)
    add_definitions(-DUSE_LOGGER)
endif()

include_directories(
    ../src
    ../build
    ../depends/ffiasm/c
    ../depends/json/single_include)

add_library(rapidsnarkStatic STATIC ${LIB_SOURCES})
set_target_properties(rapidsnarkStatic PROPERTIES OUTPUT_NAME rapidsnark)

add_library(rapidsnarkStaticFrFq STATIC ${LIB_SOURCES} ${FQ_SOURCES} ${FR_SOURCES} ${BLS12_381_FIELD_SOURCES})
set_target_properties(rapidsnarkStaticFrFq PROPERTIES POSITION_INDEPENDENT_CODE ON)
set_target_properties(rapidsnarkStaticFrFq PROPERTIES OUTPUT_NAME rapidsnark-fr-fq)

add_executable(prover main_prover.cpp)
target_link_libraries(prover rapidsnarkStatic)

add_executable(verifier main_verifier.cpp)
target_link_libraries(verifier rapidsnarkStatic)

add_library(rapidsnark SHARED ${LIB_SOURCES})

if((USE_LOGGER OR NOT USE_OPENMP) AND NOT TARGET_PLATFORM MATCHES "android")
    target_link_libraries(prover pthread)
    target_link_libraries(verifier pthread)
endif()

if(USE_SODIUM)
    target_link_libraries(prover sodium)
endif()

option(BUILD_TESTS "Build the tests" ON)

if(BUILD_TESTS)
    enable_testing()

    if(USE_BN254)
        add_executable(test_public_size test_public_size.c)
        target_link_libraries(test_public_size rapidsnarkStaticFrFq pthread)
        if(OpenMP_CXX_FOUND AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux"
           AND NOT TARGET_PLATFORM MATCHES "android")
            target_link_libraries(test_public_size OpenMP::OpenMP_CXX)
        endif()
        add_test(NAME test_public_size COMMAND test_public_size circuit_final.zkey 86
                WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/testdata)
    endif()

    # The multiexponentiations and the transforms of the Groth16 prover, on
    # every curve in the build.
    add_executable(test_msm test_msm.cpp)
    target_link_libraries(test_msm rapidsnarkStaticFrFq pthread)
    if(OpenMP_CXX_FOUND AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux"
       AND NOT TARGET_PLATFORM MATCHES "android")
        target_link_libraries(test_msm OpenMP::OpenMP_CXX)
    endif()
    add_test(NAME test_msm COMMAND test_msm)

    if(USE_BLS12_381)
        # BLS12-381 group arithmetic against EIP-2537 and zkcrypto/arkworks vectors.
        add_executable(test_bls12_381_vectors test_bls12_381_vectors.cpp)
        target_link_libraries(test_bls12_381_vectors rapidsnarkStatic)
        if(OpenMP_CXX_FOUND AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
            target_link_libraries(test_bls12_381_vectors OpenMP::OpenMP_CXX)
        endif()
        add_test(NAME bls12_381_vectors
                COMMAND test_bls12_381_vectors ${CMAKE_SOURCE_DIR}/testdata/bls12381/vectors)

        # snarkjs's own proofs of the test circuits verify, and fail against
        # the wrong public signals.
        set(BLS_CIRCUITS ${CMAKE_SOURCE_DIR}/testdata/bls12381/circuits)
        foreach(circuit snarkjs_multiplier cubic repeated_squaring repeated_mul)
            add_test(NAME bls12_381_verify_${circuit}
                    COMMAND verifier ${BLS_CIRCUITS}/${circuit}/verification_key.json
                                     ${BLS_CIRCUITS}/${circuit}/public.json
                                     ${BLS_CIRCUITS}/${circuit}/proof.json)
            set_tests_properties(bls12_381_verify_${circuit}
                    PROPERTIES PASS_REGULAR_EXPRESSION "Result: Valid proof")
        endforeach()
        add_test(NAME bls12_381_verify_rejects_wrong_public
                COMMAND verifier ${BLS_CIRCUITS}/repeated_mul/verification_key.json
                                 ${BLS_CIRCUITS}/repeated_mul/wrong_public.json
                                 ${BLS_CIRCUITS}/repeated_mul/proof.json)
        add_test(NAME bls12_381_verify_rejects_bad_public
                COMMAND verifier ${BLS_CIRCUITS}/cubic/verification_key.json
                                 ${BLS_CIRCUITS}/cubic/bad_public.json
                                 ${BLS_CIRCUITS}/cubic/proof.json)
        # snarkjs's proof with a point of order 3 added to pi_a: it still
        # passes the pairing check, but pi_a is outside the subgroup.
        add_test(NAME bls12_381_verify_rejects_point_outside_subgroup
                COMMAND verifier ${BLS_CIRCUITS}/repeated_mul/verification_key.json
                                 ${BLS_CIRCUITS}/repeated_mul/public.json
                                 ${BLS_CIRCUITS}/repeated_mul/proof_not_in_subgroup.json)
        # The public signal plus r, which is the same field element.
        add_test(NAME bls12_381_verify_rejects_unreduced_public
                COMMAND verifier ${BLS_CIRCUITS}/repeated_mul/verification_key.json
                                 ${BLS_CIRCUITS}/repeated_mul/public_not_reduced.json
                                 ${BLS_CIRCUITS}/repeated_mul/proof.json)
        # A coordinate of pi_a plus q, which is the same point written another way.
        add_test(NAME bls12_381_verify_rejects_aliased_proof
                COMMAND verifier ${BLS_CIRCUITS}/repeated_mul/verification_key.json
                                 ${BLS_CIRCUITS}/repeated_mul/public.json
                                 ${BLS_CIRCUITS}/repeated_mul/proof_aliased.json)
        # pi_a with a third coordinate that is not 1.
        add_test(NAME bls12_381_verify_rejects_proof_not_affine
                COMMAND verifier ${BLS_CIRCUITS}/repeated_mul/verification_key.json
                                 ${BLS_CIRCUITS}/repeated_mul/public.json
                                 ${BLS_CIRCUITS}/repeated_mul/proof_not_affine.json)
        set_tests_properties(bls12_381_verify_rejects_wrong_public bls12_381_verify_rejects_bad_public
                bls12_381_verify_rejects_point_outside_subgroup bls12_381_verify_rejects_unreduced_public
                bls12_381_verify_rejects_aliased_proof bls12_381_verify_rejects_proof_not_affine
                PROPERTIES PASS_REGULAR_EXPRESSION "Result: Invalid proof")
        # The public signal after a space, which is not a number.
        add_test(NAME bls12_381_verify_refuses_public_not_decimal
                COMMAND verifier ${BLS_CIRCUITS}/repeated_mul/verification_key.json
                                 ${BLS_CIRCUITS}/repeated_mul/public_not_decimal.json
                                 ${BLS_CIRCUITS}/repeated_mul/proof.json)
        set_tests_properties(bls12_381_verify_refuses_public_not_decimal
                PROPERTIES PASS_REGULAR_EXPRESSION "Error: invalid inputs data")
    endif()

    # Keccak-256, which the PLONK transcript hashes with, against known answers.
    add_executable(test_keccak256 test_keccak256.cpp keccak256.cpp)
    add_test(NAME keccak256 COMMAND test_keccak256)

    # The PLONK and FFLONK provers give the proofs snarkjs gives with the same
    # blinding values, on every curve in the build.
    add_executable(test_plonk_fflonk_vectors test_plonk_fflonk_vectors.cpp)
    target_link_libraries(test_plonk_fflonk_vectors rapidsnarkStatic)

    # The library functions for a zkey of any protocol, next to the Groth16 ones.
    add_executable(test_prover_api test_prover_api.cpp)
    target_link_libraries(test_prover_api rapidsnarkStatic pthread)

    if(OpenMP_CXX_FOUND AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        target_link_libraries(test_plonk_fflonk_vectors OpenMP::OpenMP_CXX)
        target_link_libraries(test_prover_api OpenMP::OpenMP_CXX)
    endif()

    add_test(NAME plonk_fflonk_vectors
            COMMAND test_plonk_fflonk_vectors ${CMAKE_SOURCE_DIR}/testdata/plonk_fflonk)
    add_test(NAME prover_api
            COMMAND test_prover_api ${CMAKE_SOURCE_DIR}/testdata)

    # A curve left out of the build must be refused by name, not mis-proved.
    foreach(protocol plonk fflonk)
        if(NOT USE_BN254)
            add_test(NAME bn254_excluded_${protocol}_prover
                    COMMAND prover ${CMAKE_SOURCE_DIR}/testdata/plonk_fflonk/bn254/pub4/${protocol}.zkey
                                   ${CMAKE_SOURCE_DIR}/testdata/plonk_fflonk/bn254/pub4/witness.wtns
                                   excluded_proof.json excluded_public.json)
            set_tests_properties(bn254_excluded_${protocol}_prover
                    PROPERTIES PASS_REGULAR_EXPRESSION "USE_BN254=OFF")
        endif()
        if(NOT USE_BLS12_381)
            add_test(NAME bls12_381_excluded_${protocol}_prover
                    COMMAND prover ${CMAKE_SOURCE_DIR}/testdata/plonk_fflonk/bls12381/pub4/${protocol}.zkey
                                   ${CMAKE_SOURCE_DIR}/testdata/plonk_fflonk/bls12381/pub4/witness.wtns
                                   excluded_proof.json excluded_public.json)
            set_tests_properties(bls12_381_excluded_${protocol}_prover
                    PROPERTIES PASS_REGULAR_EXPRESSION "USE_BLS12_381=OFF")
        endif()
    endforeach()

    if(NOT USE_BN254)
        add_test(NAME bn254_excluded_prover
                COMMAND prover ${CMAKE_SOURCE_DIR}/testdata/circuit_final.zkey
                               ${CMAKE_SOURCE_DIR}/testdata/witness.wtns
                               excluded_proof.json excluded_public.json)
        add_test(NAME bn254_excluded_verifier
                COMMAND verifier ${CMAKE_SOURCE_DIR}/testdata/verification_key.json
                                 ${CMAKE_SOURCE_DIR}/testdata/verification_key.json
                                 ${CMAKE_SOURCE_DIR}/testdata/verification_key.json)
        set_tests_properties(bn254_excluded_prover bn254_excluded_verifier
                PROPERTIES PASS_REGULAR_EXPRESSION "USE_BN254=OFF")
    endif()

    if(NOT USE_BLS12_381)
        set(BLS_FIXTURE ${CMAKE_SOURCE_DIR}/testdata/bls12381/circuits/snarkjs_multiplier)
        add_test(NAME bls12_381_excluded_prover
                COMMAND prover ${BLS_FIXTURE}/circuit_final.zkey ${BLS_FIXTURE}/witness.wtns
                               excluded_proof.json excluded_public.json)
        add_test(NAME bls12_381_excluded_verifier
                COMMAND verifier ${BLS_FIXTURE}/verification_key.json
                                 ${BLS_FIXTURE}/public.json ${BLS_FIXTURE}/proof.json)
        set_tests_properties(bls12_381_excluded_prover bls12_381_excluded_verifier
                PROPERTIES PASS_REGULAR_EXPRESSION "USE_BLS12_381=OFF")
    endif()
endif()

if(OpenMP_CXX_FOUND)

    if(TARGET_PLATFORM MATCHES "android")
        target_link_libraries(prover -static-openmp -fopenmp)
        target_link_libraries(verifier -static-openmp -fopenmp)
        target_link_libraries(rapidsnark -static-openmp -fopenmp)

    elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        target_link_libraries(prover OpenMP::OpenMP_CXX)
        target_link_libraries(verifier OpenMP::OpenMP_CXX)
    endif()

endif()


# Unit tests of the BN254 field code.
if(USE_BN254)
    add_executable(test_prover test_prover.cpp)
endif()
