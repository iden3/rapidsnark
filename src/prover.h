#ifndef PROVER_HPP
#define PROVER_HPP

#ifdef __cplusplus
extern "C" {
#endif

// Error codes returned by the functions.
#define PROVER_OK                     0x0
#define PROVER_ERROR                  0x1
#define PROVER_ERROR_SHORT_BUFFER     0x2
#define PROVER_INVALID_WITNESS_LENGTH 0x3

/*
 * There are two sets of functions.
 *
 * The rapidsnark_* functions, at the end of this file, take a zkey of any
 * protocol rapidsnark proves, Groth16, PLONK or FFLONK, and pick the prover
 * from the zkey. The command line prover uses them.
 *
 * The groth16_* functions take Groth16 zkeys only and refuse any other.
 *
 * Both take zkeys on any curve in the build (BN254 and BLS12-381).
 */

/**
 * Calculates buffer size to output public signals as json string
 * @returns PROVER_OK in case of success, and the size of public buffer is written to public_size
 */
int
groth16_public_size_for_zkey_buf(
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize);

/**
 * groth16_public_size_for_zkey_file calculates minimum buffer size for
 * JSON-formatted public signals. The calculated buffer size is written
 * to the public_size variable.
 *
 * @return error code:
 *        PROVER_OK (0) - in case of success
 *        PROVER_ERROR - in case of an error, error_msg contains the error message
 */
int
groth16_public_size_for_zkey_file(
    const char          *zkey_fname,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize);

/**
 * Returns buffer size to output a Groth16 proof as json string.
 * The size fits a proof on any supported curve (BN254 and BLS12-381).
 */
void
groth16_proof_size(
    unsigned long long *proof_size);

/**
 * Initializes 'prover_object' with a pointer to a new prover object.
 * @return error code:
 *         PROVER_OK - in case of success
 *         PROVER_ERROR - in case of an error
 */
int
groth16_prover_create(
    void                **prover_object,
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize);

/**
 * Initializes 'prover_object' with a pointer to a new prover object.
 * @return error code:
 *         PROVER_OK - in case of success
 *         PROVER_ERROR - in case of an error
 */
int
groth16_prover_create_zkey_file(
    void                **prover_object,
    const char          *zkey_file_path,
    char                *error_msg,
    unsigned long long   error_msg_maxsize);

/**
 * Proves 'wtns_buffer' and saves results to 'proof_buffer' and 'public_buffer'.
 *
 * @param prover_object Prover object created by groth16_prover_create
 * @param wtns_buffer Witness data buffer
 * @param wtns_size Size of witness buffer
 * @param proof_buffer Buffer for proof output (JSON string)
 * @param proof_size [in/out] On input: buffer size. On output: bytes written (excluding null terminator)
 * @param public_buffer Buffer for public signals output (JSON string)
 * @param public_size [in/out] On input: buffer size. On output: bytes written (excluding null terminator)
 * @param error_msg Buffer for error message
 * @param error_msg_maxsize Size of error message buffer
 *
 * @return error code:
 *         PROVER_OK - success, proof_size and public_size contain bytes written (excluding null terminator)
 *         PROVER_ERROR_SHORT_BUFFER - buffers too small for generated proof/public signals,
 *                                      proof_size and public_size are updated with required sizes
 *         PROVER_INVALID_WITNESS_LENGTH - witness length doesn't match circuit
 *         PROVER_ERROR - other error, see error_msg
 */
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
    unsigned long long   error_msg_maxsize);

/**
 * Destroys 'prover_object'.
 */
void
groth16_prover_destroy(void *prover_object);

/**
 * groth16_prover
 * @return error code:
 *         PROVER_OK - in case of success
 *         PROVER_ERROR_SHORT_BUFFER - buffers too small, proof_size and public_size updated with required sizes
 *         PROVER_INVALID_WITNESS_LENGTH - witness length doesn't match circuit
 *         PROVER_ERROR - other error, see error_msg
 */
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
    unsigned long long   error_msg_maxsize);

/**
 * groth16_prover_zkey_file
 * @return error code:
 *         PROVER_OK - in case of success
 *         PROVER_ERROR_SHORT_BUFFER - buffers too small, proof_size and public_size updated with required sizes
 *         PROVER_INVALID_WITNESS_LENGTH - witness length doesn't match circuit
 *         PROVER_ERROR - other error, see error_msg
 */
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
    unsigned long long   error_msg_maxsize);

/*
 * Functions for a zkey of any protocol: Groth16, PLONK or FFLONK. The
 * protocol and the curve are read from the zkey.
 *
 * The proof is the JSON that snarkjs writes for the protocol, and verifies
 * with snarkjs. With PLONK and FFLONK a witness that does not satisfy the
 * circuit is an error (PROVER_ERROR), where Groth16 gives a proof that does
 * not verify.
 */

/**
 * Calculates the buffer size for the public signals of a proof as a JSON
 * string, and writes it to public_size.
 *
 * @return error code:
 *         PROVER_OK - in case of success
 *         PROVER_ERROR - in case of an error, error_msg contains the error message
 */
int
rapidsnark_public_size_for_zkey_buf(
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize);

int
rapidsnark_public_size_for_zkey_file(
    const char          *zkey_file_path,
    unsigned long long  *public_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize);

/**
 * Calculates the buffer size for a proof as a JSON string, and writes it to
 * proof_size. It depends on the protocol and the curve of the zkey: a PLONK
 * or FFLONK proof is larger than the size groth16_proof_size gives.
 *
 * @return error code:
 *         PROVER_OK - in case of success
 *         PROVER_ERROR - in case of an error, error_msg contains the error message
 */
int
rapidsnark_proof_size_for_zkey_buf(
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    unsigned long long  *proof_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize);

int
rapidsnark_proof_size_for_zkey_file(
    const char          *zkey_file_path,
    unsigned long long  *proof_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize);

/**
 * Initializes 'prover_object' with a pointer to a new prover object, to make
 * any number of proofs with rapidsnark_prover_prove.
 *
 * The prover reads from 'zkey_buffer' for as long as it lives: the buffer
 * must stay valid and unchanged until rapidsnark_prover_destroy.
 *
 * @return error code:
 *         PROVER_OK - in case of success
 *         PROVER_ERROR - in case of an error
 */
int
rapidsnark_prover_create(
    void                **prover_object,
    const void          *zkey_buffer,
    unsigned long long   zkey_size,
    char                *error_msg,
    unsigned long long   error_msg_maxsize);

/**
 * As rapidsnark_prover_create, from a zkey file. The prover keeps the file
 * mapped until rapidsnark_prover_destroy.
 */
int
rapidsnark_prover_create_zkey_file(
    void                **prover_object,
    const char          *zkey_file_path,
    char                *error_msg,
    unsigned long long   error_msg_maxsize);

/**
 * Proves 'wtns_buffer' and saves results to 'proof_buffer' and 'public_buffer'.
 *
 * @param prover_object Prover object created by rapidsnark_prover_create
 * @param wtns_buffer Witness data buffer
 * @param wtns_size Size of witness buffer
 * @param proof_buffer Buffer for proof output (JSON string)
 * @param proof_size [in/out] On input: buffer size. On output: bytes written (excluding null terminator)
 * @param public_buffer Buffer for public signals output (JSON string)
 * @param public_size [in/out] On input: buffer size. On output: bytes written (excluding null terminator)
 * @param error_msg Buffer for error message
 * @param error_msg_maxsize Size of error message buffer
 *
 * @return error code:
 *         PROVER_OK - success, proof_size and public_size contain bytes written (excluding null terminator)
 *         PROVER_ERROR_SHORT_BUFFER - buffers too small for generated proof/public signals,
 *                                      proof_size and public_size are updated with required sizes
 *         PROVER_INVALID_WITNESS_LENGTH - witness length doesn't match circuit
 *         PROVER_ERROR - other error, see error_msg. With PLONK and FFLONK this includes
 *                        a witness that does not satisfy the circuit.
 */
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
    unsigned long long   error_msg_maxsize);

/**
 * Destroys 'prover_object'.
 */
void
rapidsnark_prover_destroy(void *prover_object);

/**
 * Makes one proof: creates a prover, proves and destroys the prover.
 *
 * @return error code: as rapidsnark_prover_prove
 */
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
    unsigned long long   error_msg_maxsize);

/**
 * As rapidsnark_prove, from a zkey file.
 */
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
    unsigned long long   error_msg_maxsize);

#ifdef __cplusplus
}
#endif


#endif // PROVER_HPP
