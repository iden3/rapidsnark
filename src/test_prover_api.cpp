// Checks the functions of prover.h that take a zkey of any protocol
// (rapidsnark_*), next to the Groth16-only ones (groth16_*): that the
// protocol is picked from the zkey, the buffer sizes, the error codes, and
// that a prover made from a zkey file keeps working after it is made.
//
// Every Groth16 proof made here is verified with groth16_verify. The PLONK
// and FFLONK proofs are checked elsewhere: against snarkjs's proofs in
// test_plonk_fflonk_vectors, and with snarkjs in tools/test_plonk_fflonk.sh.
//
// Usage: test_prover_api <testdata directory>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "prover.h"
#include "verifier.h"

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

std::vector<char> readFile(const std::string &path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        throw std::runtime_error("cannot open " + path);
    }
    return std::vector<char>(std::istreambuf_iterator<char>(f), {});
}

json readJson(const std::string &path)
{
    std::ifstream f(path);
    if (!f) {
        throw std::runtime_error("cannot open " + path);
    }
    return json::parse(f);
}

uint32_t readU32(const std::vector<char> &file, size_t pos)
{
    uint32_t v;
    memcpy(&v, &file.at(pos + 3) - 3, 4);
    return v;
}

void writeU32(std::vector<char> &file, size_t pos, uint32_t v)
{
    memcpy(&file.at(pos + 3) - 3, &v, 4);
}

// Where the data of a section starts in a zkey or wtns file.
size_t sectionStart(const std::vector<char> &file, uint32_t section)
{
    const uint32_t nSections = readU32(file, 8);
    size_t pos = 12;

    for (uint32_t i = 0; i < nSections; i++) {
        const uint32_t type = readU32(file, pos);
        uint64_t size;
        memcpy(&size, &file.at(pos + 11) - 7, 8);
        if (type == section) {
            return pos + 12;
        }
        pos += 12 + size;
    }
    throw std::runtime_error("section not found");
}

// The outcome of a call that makes a proof.
struct Result {
    int                 code;
    std::string         error;
    std::string         proof;
    std::string         publicSignals;
    unsigned long long  proofSize;
    unsigned long long  publicSize;
};

// Calls a proving function with buffers of the given sizes.
template <typename Call>
Result prove(unsigned long long proofCapacity, unsigned long long publicCapacity, Call call)
{
    std::vector<char> proof(proofCapacity + 1, 'x');
    std::vector<char> pub(publicCapacity + 1, 'x');
    char error[1024] = "";

    Result r;
    r.proofSize = proofCapacity;
    r.publicSize = publicCapacity;
    r.code = call(proof.data(), &r.proofSize, pub.data(), &r.publicSize, error, sizeof(error));
    r.error = error;

    // Nothing is written past the sizes given.
    check(proof[proofCapacity] == 'x' && pub[publicCapacity] == 'x', "the buffers are not overrun");

    if (r.code == PROVER_OK) {
        r.proof = proof.data();
        r.publicSignals = pub.data();
    }
    return r;
}

struct Sizes {
    unsigned long long proof;
    unsigned long long publicSignals;
};

struct Fixture {
    std::string       name;
    std::string       zkeyPath;
    std::vector<char> zkey;
    std::vector<char> wtns;
    std::string       protocol;
    std::string       curve;
    json              publicSignals;
    std::string       verificationKey;   // of a Groth16 circuit
};

// A proof that came back right: the sizes, the text, the protocol and the
// curve. A Groth16 proof must also verify.
void checkProof(const std::string &name, const Result &r, const Sizes &sizes, const Fixture &f)
{
    const std::string &protocol = f.protocol;
    const std::string &curve = f.curve;
    const json &publicSignals = f.publicSignals;

    check(r.code == PROVER_OK, name + ": proves (" + r.error + ")");
    if (r.code != PROVER_OK) {
        return;
    }

    check(r.proof.size() == r.proofSize && r.publicSignals.size() == r.publicSize,
          name + ": the sizes returned are those of the texts");
    check(r.proofSize < sizes.proof && r.publicSize < sizes.publicSignals,
          name + ": the texts fit in the sizes the size functions give");

    const json proof = json::parse(r.proof);
    check(proof.at("protocol") == protocol, name + ": the proof is " + protocol);
    if (protocol != "groth16") {
        check(proof.at("curve") == curve, name + ": the proof names the curve");
    }
    check(json::parse(r.publicSignals) == publicSignals, name + ": the public signals");

    if (protocol == "groth16") {
        char error[1024] = "";

        check(groth16_verify(r.proof.c_str(), r.publicSignals.c_str(), f.verificationKey.c_str(),
                             error, sizeof(error)) == VERIFIER_VALID_PROOF,
              name + ": the proof verifies (" + error + ")");

        // And not with another public signal, when the circuit has one.
        json other = publicSignals;
        if (!other.empty()) {
            other[0] = other[0] == "1" ? "2" : "1";
            check(groth16_verify(r.proof.c_str(), other.dump().c_str(), f.verificationKey.c_str(),
                                 error, sizeof(error)) == VERIFIER_INVALID_PROOF,
                  name + ": the proof does not verify with another public signal");
        }
    }
}

Sizes checkSizes(const Fixture &f)
{
    char error[1024] = "";
    Sizes buf = { 0, 0 };
    Sizes file = { 0, 0 };

    check(rapidsnark_proof_size_for_zkey_buf(f.zkey.data(), f.zkey.size(), &buf.proof, error, sizeof(error)) == PROVER_OK,
          f.name + ": proof size from a buffer (" + error + ")");
    check(rapidsnark_proof_size_for_zkey_file(f.zkeyPath.c_str(), &file.proof, error, sizeof(error)) == PROVER_OK,
          f.name + ": proof size from a file (" + error + ")");
    check(rapidsnark_public_size_for_zkey_buf(f.zkey.data(), f.zkey.size(), &buf.publicSignals, error, sizeof(error)) == PROVER_OK,
          f.name + ": public size from a buffer (" + error + ")");
    check(rapidsnark_public_size_for_zkey_file(f.zkeyPath.c_str(), &file.publicSignals, error, sizeof(error)) == PROVER_OK,
          f.name + ": public size from a file (" + error + ")");

    check(buf.proof == file.proof && buf.publicSignals == file.publicSignals,
          f.name + ": the sizes are the same from a buffer and from a file");
    check(buf.publicSignals == f.publicSignals.size() * 82 + 4, f.name + ": public size");

    return buf;
}

// Every way of making a proof with the functions for any protocol.
void testAnyProtocol(const Fixture &f)
{
    const Sizes sizes = checkSizes(f);

    Result once = prove(sizes.proof, sizes.publicSignals, [&] (char *proof, unsigned long long *proofSize,
            char *pub, unsigned long long *pubSize, char *error, unsigned long long errorSize) {
        return rapidsnark_prove(f.zkey.data(), f.zkey.size(), f.wtns.data(), f.wtns.size(),
                                proof, proofSize, pub, pubSize, error, errorSize);
    });
    checkProof(f.name + ", rapidsnark_prove", once, sizes, f);

    Result fromFile = prove(sizes.proof, sizes.publicSignals, [&] (char *proof, unsigned long long *proofSize,
            char *pub, unsigned long long *pubSize, char *error, unsigned long long errorSize) {
        return rapidsnark_prove_zkey_file(f.zkeyPath.c_str(), f.wtns.data(), f.wtns.size(),
                                          proof, proofSize, pub, pubSize, error, errorSize);
    });
    checkProof(f.name + ", rapidsnark_prove_zkey_file", fromFile, sizes, f);

    // A prover object makes any number of proofs, and each is different.
    for (int fromPath = 0; fromPath < 2; fromPath++) {
        const std::string name = f.name + (fromPath ? ", rapidsnark_prover_create_zkey_file" : ", rapidsnark_prover_create");
        char error[1024] = "";
        void *prover = NULL;

        const int created = fromPath
            ? rapidsnark_prover_create_zkey_file(&prover, f.zkeyPath.c_str(), error, sizeof(error))
            : rapidsnark_prover_create(&prover, f.zkey.data(), f.zkey.size(), error, sizeof(error));
        check(created == PROVER_OK && prover != NULL, name + ": creates a prover (" + error + ")");
        if (created != PROVER_OK) {
            continue;
        }

        std::string previous;
        for (int i = 0; i < 3; i++) {
            Result r = prove(sizes.proof, sizes.publicSignals, [&] (char *proof, unsigned long long *proofSize,
                    char *pub, unsigned long long *pubSize, char *err, unsigned long long errSize) {
                return rapidsnark_prover_prove(prover, f.wtns.data(), f.wtns.size(),
                                               proof, proofSize, pub, pubSize, err, errSize);
            });
            checkProof(name + ", proof " + std::to_string(i + 1), r, sizes, f);
            check(r.proof != previous, name + ": each proof is different");
            previous = r.proof;
        }

        // Buffers that are too small: the sizes needed come back.
        Result small = prove(10, sizes.publicSignals, [&] (char *proof, unsigned long long *proofSize,
                char *pub, unsigned long long *pubSize, char *err, unsigned long long errSize) {
            return rapidsnark_prover_prove(prover, f.wtns.data(), f.wtns.size(),
                                           proof, proofSize, pub, pubSize, err, errSize);
        });
        check(small.code == PROVER_ERROR_SHORT_BUFFER, name + ": a short proof buffer is reported as such");
        check(small.proofSize > 10 && small.proofSize <= sizes.proof, name + ": with the size needed");

        rapidsnark_prover_destroy(prover);
    }
}

void testGroth16Functions(const Fixture &f)
{
    char error[1024] = "";
    unsigned long long proofSize = 0;
    unsigned long long publicSize = 0;

    groth16_proof_size(&proofSize);

    if (f.protocol != "groth16") {
        // They refuse any other protocol, as before.
        const std::string expected = "zkey file is not groth16";

        check(groth16_public_size_for_zkey_buf(f.zkey.data(), f.zkey.size(), &publicSize, error, sizeof(error)) == PROVER_ERROR
              && error == expected, f.name + ": groth16_public_size_for_zkey_buf refuses the zkey");

        error[0] = 0;
        check(groth16_public_size_for_zkey_file(f.zkeyPath.c_str(), &publicSize, error, sizeof(error)) == PROVER_ERROR
              && error == expected, f.name + ": groth16_public_size_for_zkey_file refuses the zkey");

        error[0] = 0;
        void *prover = NULL;
        check(groth16_prover_create(&prover, f.zkey.data(), f.zkey.size(), error, sizeof(error)) == PROVER_ERROR
              && error == expected && prover == NULL, f.name + ": groth16_prover_create refuses the zkey");

        error[0] = 0;
        check(groth16_prover_create_zkey_file(&prover, f.zkeyPath.c_str(), error, sizeof(error)) == PROVER_ERROR
              && error == expected && prover == NULL, f.name + ": groth16_prover_create_zkey_file refuses the zkey");

        Result r = prove(4096, 4096, [&] (char *proof, unsigned long long *pSize,
                char *pub, unsigned long long *pubSize, char *err, unsigned long long errSize) {
            return groth16_prover(f.zkey.data(), f.zkey.size(), f.wtns.data(), f.wtns.size(),
                                  proof, pSize, pub, pubSize, err, errSize);
        });
        check(r.code == PROVER_ERROR && r.error == expected, f.name + ": groth16_prover refuses the zkey");

        r = prove(4096, 4096, [&] (char *proof, unsigned long long *pSize,
                char *pub, unsigned long long *pubSize, char *err, unsigned long long errSize) {
            return groth16_prover_zkey_file(f.zkeyPath.c_str(), f.wtns.data(), f.wtns.size(),
                                            proof, pSize, pub, pubSize, err, errSize);
        });
        check(r.code == PROVER_ERROR && r.error == expected, f.name + ": groth16_prover_zkey_file refuses the zkey");
        return;
    }

    check(groth16_public_size_for_zkey_buf(f.zkey.data(), f.zkey.size(), &publicSize, error, sizeof(error)) == PROVER_OK,
          f.name + ": groth16_public_size_for_zkey_buf");

    const Sizes sizes = { proofSize, publicSize };
    const Sizes any = checkSizes(f);
    check(any.proof == sizes.proof && any.publicSignals == sizes.publicSignals,
          f.name + ": both sets of functions give the same sizes");

    Result r = prove(sizes.proof, sizes.publicSignals, [&] (char *proof, unsigned long long *pSize,
            char *pub, unsigned long long *pubSize, char *err, unsigned long long errSize) {
        return groth16_prover(f.zkey.data(), f.zkey.size(), f.wtns.data(), f.wtns.size(),
                              proof, pSize, pub, pubSize, err, errSize);
    });
    checkProof(f.name + ", groth16_prover", r, sizes, f);

    r = prove(sizes.proof, sizes.publicSignals, [&] (char *proof, unsigned long long *pSize,
            char *pub, unsigned long long *pubSize, char *err, unsigned long long errSize) {
        return groth16_prover_zkey_file(f.zkeyPath.c_str(), f.wtns.data(), f.wtns.size(),
                                        proof, pSize, pub, pubSize, err, errSize);
    });
    checkProof(f.name + ", groth16_prover_zkey_file", r, sizes, f);

    // A prover made from a file reads the file while it proves, after the
    // function that made it has returned.
    for (int fromPath = 0; fromPath < 2; fromPath++) {
        const std::string name = f.name + (fromPath ? ", groth16_prover_create_zkey_file" : ", groth16_prover_create");
        void *prover = NULL;

        const int created = fromPath
            ? groth16_prover_create_zkey_file(&prover, f.zkeyPath.c_str(), error, sizeof(error))
            : groth16_prover_create(&prover, f.zkey.data(), f.zkey.size(), error, sizeof(error));
        check(created == PROVER_OK && prover != NULL, name + ": creates a prover (" + error + ")");
        if (created != PROVER_OK) {
            continue;
        }

        for (int i = 0; i < 2; i++) {
            r = prove(sizes.proof, sizes.publicSignals, [&] (char *proof, unsigned long long *pSize,
                    char *pub, unsigned long long *pubSize, char *err, unsigned long long errSize) {
                return groth16_prover_prove(prover, f.wtns.data(), f.wtns.size(),
                                            proof, pSize, pub, pubSize, err, errSize);
            });
            checkProof(name + ", proof " + std::to_string(i + 1), r, sizes, f);
        }
        groth16_prover_destroy(prover);
    }
}

// What a witness is refused for.
void checkRefused(const std::string &name, const Fixture &f, const std::vector<char> &wtns,
                  int code, const std::string &message)
{
    Result r = prove(8192, 8192, [&] (char *proof, unsigned long long *proofSize,
            char *pub, unsigned long long *pubSize, char *error, unsigned long long errorSize) {
        return rapidsnark_prove(f.zkey.data(), f.zkey.size(), wtns.data(), wtns.size(),
                                proof, proofSize, pub, pubSize, error, errorSize);
    });
    check(r.code == code && r.error.find(message) != std::string::npos,
          name + " (code " + std::to_string(r.code) + ", \"" + r.error + "\")");
}

void checkZkeyRefused(const std::string &name, const std::vector<char> &zkey, const std::string &message)
{
    char error[1024] = "";
    void *prover = NULL;
    unsigned long long size = 0;

    check(rapidsnark_prover_create(&prover, zkey.data(), zkey.size(), error, sizeof(error)) == PROVER_ERROR
          && prover == NULL && std::string(error).find(message) != std::string::npos,
          name + ": no prover (\"" + error + "\")");

    error[0] = 0;
    check(rapidsnark_proof_size_for_zkey_buf(zkey.data(), zkey.size(), &size, error, sizeof(error)) == PROVER_ERROR
          && std::string(error).find(message) != std::string::npos,
          name + ": no proof size (\"" + error + "\")");

    error[0] = 0;
    check(rapidsnark_public_size_for_zkey_buf(zkey.data(), zkey.size(), &size, error, sizeof(error)) == PROVER_ERROR
          && std::string(error).find(message) != std::string::npos,
          name + ": no public size (\"" + error + "\")");
}

// What a PLONK or FFLONK prover refuses.
void testErrors(const std::string &dir, const std::string &curve, const std::string &otherCurve, const Fixture &f)
{
    const std::string base = dir + "/plonk_fflonk/";

    checkRefused(f.name + ": a witness that does not satisfy the circuit is refused", f,
                 readFile(base + curve + "/pub4/bad_witness.wtns"),
                 PROVER_ERROR, "The witness does not satisfy the circuit");

    checkRefused(f.name + ": a witness of another circuit is refused", f,
                 readFile(base + curve + "/pub0/witness.wtns"),
                 PROVER_INVALID_WITNESS_LENGTH, "Invalid witness length");

    checkRefused(f.name + ": a witness of the other curve is refused", f,
                 readFile(base + otherCurve + "/pub4/witness.wtns"),
                 PROVER_ERROR, "different wtns curve");

    // A witness cut short, with the number of values it had.
    std::vector<char> cut(f.wtns);
    cut.resize(cut.size() - 32);
    checkRefused(f.name + ": a witness cut short is refused", f, cut, PROVER_ERROR, "");

    checkRefused(f.name + ": a file that is not a witness is refused", f, f.zkey, PROVER_ERROR, "Invalid file type");

    // A zkey that names the other protocol: its sections are not those the
    // protocol has.
    std::vector<char> mislabelled(f.zkey);
    writeU32(mislabelled, sectionStart(mislabelled, 1), f.protocol == "plonk" ? 10 : 2);
    checkZkeyRefused(f.name + ": a zkey that names another protocol", mislabelled, "");

    // A zkey of a protocol rapidsnark does not prove.
    std::vector<char> unknown(f.zkey);
    writeU32(unknown, sectionStart(unknown, 1), 77);
    checkZkeyRefused(f.name + ": a zkey of an unknown protocol", unknown, "zkey protocol not supported");

    // A header that does not agree with the sections that follow: the fields
    // after the two primes are nVars, nPublic, domainSize, nAdditions and
    // nConstraints.
    const size_t header = sectionStart(f.zkey, 2);
    const size_t n8q = readU32(f.zkey, header);
    const size_t n8r = readU32(f.zkey, header + 4 + n8q);
    const size_t fields = header + 4 + n8q + 4 + n8r;
    const char *const names[] = { "nVars", "nPublic", "domainSize", "nAdditions", "nConstraints" };

    for (size_t i = 1; i < 5; i++) {
        const uint32_t value = readU32(f.zkey, fields + 4 * i);
        for (uint32_t changed : { value * 2 + 1, (uint32_t)0xffffffff, (uint32_t)0 }) {
            if (changed == value) {
                continue;
            }
            std::vector<char> damaged(f.zkey);
            writeU32(damaged, fields + 4 * i, changed);
            checkZkeyRefused(f.name + ": a zkey with " + names[i] + " set to " + std::to_string(changed),
                             damaged, "Invalid zkey file");
        }
    }

    // A zkey whose scalar field is that of no curve rapidsnark knows: the
    // prime with its lowest byte changed.
    std::vector<char> otherField(f.zkey);
    otherField.at(header + 4 + n8q + 4) ^= 2;
    checkZkeyRefused(f.name + ": a zkey on an unknown curve", otherField, "zkey curve not supported");

    std::vector<char> truncated(f.zkey);
    truncated.resize(truncated.size() - 64);
    checkZkeyRefused(f.name + ": a zkey cut short", truncated, "");

    checkZkeyRefused(f.name + ": a file that is not a zkey", f.wtns, "Invalid file type");
}

void testArguments(const Fixture &f)
{
    char error[1024] = "";
    void *prover = NULL;
    std::vector<char> proof(8192), pub(8192);
    unsigned long long proofSize = proof.size();
    unsigned long long publicSize = pub.size();

    check(rapidsnark_prover_create(NULL, f.zkey.data(), f.zkey.size(), error, sizeof(error)) == PROVER_ERROR
          && std::string(error) == "Null prover object", "rapidsnark_prover_create without a place for the prover");
    check(rapidsnark_prover_create(&prover, NULL, 0, error, sizeof(error)) == PROVER_ERROR
          && std::string(error) == "Null zkey buffer", "rapidsnark_prover_create without a zkey");
    check(rapidsnark_prover_create_zkey_file(&prover, NULL, error, sizeof(error)) == PROVER_ERROR,
          "rapidsnark_prover_create_zkey_file without a path");
    check(rapidsnark_prover_create_zkey_file(&prover, "/nonexistent/circuit.zkey", error, sizeof(error)) == PROVER_ERROR
          && prover == NULL, "rapidsnark_prover_create_zkey_file with a file that does not exist");
    check(groth16_prover_create_zkey_file(&prover, "/nonexistent/circuit.zkey", error, sizeof(error)) == PROVER_ERROR
          && prover == NULL, "groth16_prover_create_zkey_file with a file that does not exist");
    check(rapidsnark_prove_zkey_file("/nonexistent/circuit.zkey", f.wtns.data(), f.wtns.size(), proof.data(), &proofSize,
                                     pub.data(), &publicSize, error, sizeof(error)) == PROVER_ERROR,
          "rapidsnark_prove_zkey_file with a file that does not exist");
    check(rapidsnark_proof_size_for_zkey_file("/nonexistent/circuit.zkey", &proofSize, error, sizeof(error)) == PROVER_ERROR,
          "rapidsnark_proof_size_for_zkey_file with a file that does not exist");
    check(rapidsnark_public_size_for_zkey_file("/nonexistent/circuit.zkey", &publicSize, error, sizeof(error)) == PROVER_ERROR,
          "rapidsnark_public_size_for_zkey_file with a file that does not exist");

    check(rapidsnark_prover_prove(NULL, f.wtns.data(), f.wtns.size(), proof.data(), &proofSize,
                                  pub.data(), &publicSize, error, sizeof(error)) == PROVER_ERROR
          && std::string(error) == "Null prover object", "rapidsnark_prover_prove without a prover");

    check(rapidsnark_prover_create(&prover, f.zkey.data(), f.zkey.size(), error, sizeof(error)) == PROVER_OK,
          "a prover for the argument checks");
    if (prover != NULL) {
        proofSize = proof.size();
        publicSize = pub.size();
        check(rapidsnark_prover_prove(prover, NULL, 0, proof.data(), &proofSize,
                                      pub.data(), &publicSize, error, sizeof(error)) == PROVER_ERROR
              && std::string(error) == "Null witness buffer", "rapidsnark_prover_prove without a witness");
        check(rapidsnark_prover_prove(prover, f.wtns.data(), f.wtns.size(), NULL, &proofSize,
                                      pub.data(), &publicSize, error, sizeof(error)) == PROVER_ERROR
              && std::string(error) == "Null proof buffer", "rapidsnark_prover_prove without a proof buffer");
        check(rapidsnark_prover_prove(prover, f.wtns.data(), f.wtns.size(), proof.data(), NULL,
                                      pub.data(), &publicSize, error, sizeof(error)) == PROVER_ERROR
              && std::string(error) == "Null proof size", "rapidsnark_prover_prove without a proof size");
        check(rapidsnark_prover_prove(prover, f.wtns.data(), f.wtns.size(), proof.data(), &proofSize,
                                      NULL, &publicSize, error, sizeof(error)) == PROVER_ERROR
              && std::string(error) == "Null public buffer", "rapidsnark_prover_prove without a public buffer");
        check(rapidsnark_prover_prove(prover, f.wtns.data(), f.wtns.size(), proof.data(), &proofSize,
                                      pub.data(), NULL, error, sizeof(error)) == PROVER_ERROR
              && std::string(error) == "Null public size", "rapidsnark_prover_prove without a public size");

        // Errors are reported also when there is nowhere to write the message.
        std::vector<char> notWtns(f.zkey);
        proofSize = proof.size();
        publicSize = pub.size();
        check(rapidsnark_prover_prove(prover, notWtns.data(), notWtns.size(), proof.data(), &proofSize,
                                      pub.data(), &publicSize, NULL, 0) == PROVER_ERROR,
              "rapidsnark_prover_prove without a place for the error message");

        rapidsnark_prover_destroy(prover);
    }
    rapidsnark_prover_destroy(NULL);
    groth16_prover_destroy(NULL);
}

// What a Groth16 prover refuses.
void testGroth16Errors(const Fixture &f)
{
    // The fields of the header after the two primes are nVars, nPublic and
    // domainSize. The transforms of the prover take a power of two: with
    // zero they would never end, and with any other size they would run past
    // their arrays.
    const size_t header = sectionStart(f.zkey, 2);
    const size_t n8q = readU32(f.zkey, header);
    const size_t n8r = readU32(f.zkey, header + 4 + n8q);
    const size_t domainSizeAt = header + 4 + n8q + 4 + n8r + 8;
    const uint32_t domainSize = readU32(f.zkey, domainSizeAt);

    check(domainSize >= 2 && (domainSize & (domainSize - 1)) == 0, f.name + ": the domain size is where it is read");

    for (uint32_t changed : { (uint32_t)0, domainSize - 1, domainSize + 1, domainSize * 3, (uint32_t)0xffffffff }) {
        std::vector<char> damaged(f.zkey);
        writeU32(damaged, domainSizeAt, changed);
        checkZkeyRefused(f.name + ": a zkey with domainSize set to " + std::to_string(changed),
                         damaged, "Invalid zkey file: the domain size is not a power of two");
    }
}

// Provers of one domain size share their FFT and coset tables. Here two of
// them prove at the same time from two threads, one is destroyed, and the
// other goes on proving with the tables both were using.
void testSharedTables(const Fixture &f)
{
    const Sizes sizes = checkSizes(f);
    const int nProvers = 2;
    const int nProofs = 4;
    char error[1024] = "";
    void *provers[nProvers] = { NULL, NULL };

    for (int i = 0; i < nProvers; i++) {
        check(rapidsnark_prover_create(&provers[i], f.zkey.data(), f.zkey.size(), error, sizeof(error)) == PROVER_OK
              && provers[i] != NULL, f.name + ": prover " + std::to_string(i + 1) + " of two (" + error + ")");
        if (provers[i] == NULL) {
            for (int j = 0; j < i; j++) {
                rapidsnark_prover_destroy(provers[j]);
            }
            return;
        }
    }

    // The checks count on the main thread only.
    std::vector<Result> results(nProvers * nProofs);
    std::vector<std::thread> threads;

    for (int i = 0; i < nProvers; i++) {
        threads.emplace_back([&, i] {
            for (int j = 0; j < nProofs; j++) {
                std::vector<char> proof(sizes.proof), pub(sizes.publicSignals);
                char err[1024] = "";
                Result &r = results[i * nProofs + j];

                r.proofSize = proof.size();
                r.publicSize = pub.size();
                r.code = rapidsnark_prover_prove(provers[i], f.wtns.data(), f.wtns.size(), proof.data(), &r.proofSize,
                                                 pub.data(), &r.publicSize, err, sizeof(err));
                r.error = err;
                if (r.code == PROVER_OK) {
                    r.proof = proof.data();
                    r.publicSignals = pub.data();
                }
            }
        });
    }
    for (std::thread &thread : threads) {
        thread.join();
    }

    for (int i = 0; i < nProvers; i++) {
        for (int j = 0; j < nProofs; j++) {
            checkProof(f.name + ", two provers at once, prover " + std::to_string(i + 1) + ", proof " + std::to_string(j + 1),
                       results[i * nProofs + j], sizes, f);
        }
    }

    rapidsnark_prover_destroy(provers[0]);

    Result after = prove(sizes.proof, sizes.publicSignals, [&] (char *proof, unsigned long long *proofSize,
            char *pub, unsigned long long *pubSize, char *err, unsigned long long errSize) {
        return rapidsnark_prover_prove(provers[1], f.wtns.data(), f.wtns.size(),
                                       proof, proofSize, pub, pubSize, err, errSize);
    });
    checkProof(f.name + ", a prover after the other of its size is destroyed", after, sizes, f);

    rapidsnark_prover_destroy(provers[1]);
}

// A PLONK or FFLONK key of testdata/plonk_fflonk, with its witness.
Fixture snarkjsFixture(const std::string &dir, const std::string &curveDir, const std::string &curve,
                       const std::string &circuit, const std::string &protocol)
{
    const std::string base = dir + "/plonk_fflonk/" + curveDir + "/" + circuit + "/";
    Fixture f;

    f.name = curveDir + "/" + circuit + " " + protocol;
    f.zkeyPath = base + protocol + ".zkey";
    f.zkey = readFile(f.zkeyPath);
    f.wtns = readFile(base + "witness.wtns");
    f.protocol = protocol;
    f.curve = curve;
    f.publicSignals = readJson(base + protocol + "_vectors.json").at("cases").at(0).at("publicSignals");
    return f;
}

Fixture groth16Fixture(const std::string &name, const std::string &base, const std::string &curve)
{
    Fixture f;

    f.name = name;
    f.zkeyPath = base + "circuit_final.zkey";
    f.zkey = readFile(f.zkeyPath);
    f.wtns = readFile(base + "witness.wtns");
    f.protocol = "groth16";
    f.curve = curve;
    f.verificationKey = readJson(base + "verification_key.json").dump();

    // The public signals are the first values of the witness, after the constant 1.
    unsigned long long publicSize = 0;
    char error[1024] = "";
    if (groth16_public_size_for_zkey_buf(f.zkey.data(), f.zkey.size(), &publicSize, error, sizeof(error)) != PROVER_OK) {
        throw std::runtime_error(name + ": " + error);
    }
    const size_t nPublic = (publicSize - 4) / 82;
    const size_t values = sectionStart(f.wtns, 2);

    f.publicSignals = json::array();
    for (size_t i = 1; i <= nPublic; i++) {
        // Little-endian, 32 bytes on both curves.
        std::string hex;
        for (size_t j = 32; j > 0; j--) {
            static const char digits[] = "0123456789abcdef";
            const unsigned char byte = (unsigned char)f.wtns.at(values + 32 * i + j - 1);
            hex += digits[byte >> 4];
            hex += digits[byte & 15];
        }
        // In decimal, by long division of the hexadecimal digits.
        std::string decimal;
        while (hex.find_first_not_of('0') != std::string::npos) {
            int remainder = 0;
            for (char &c : hex) {
                const int digit = (c <= '9' ? c - '0' : c - 'a' + 10) + 16 * remainder;
                c = "0123456789abcdef"[digit / 10];
                remainder = digit % 10;
            }
            decimal.insert(decimal.begin(), (char)('0' + remainder));
        }
        f.publicSignals.push_back(decimal.empty() ? "0" : decimal);
    }
    return f;
}

void testCurve(const std::string &dir, const std::string &curveDir, const std::string &curve,
               const std::string &otherCurveDir, const Fixture &groth16)
{
    testAnyProtocol(groth16);
    testGroth16Functions(groth16);
    testGroth16Errors(groth16);
    testSharedTables(groth16);

    for (const char *protocol : { "plonk", "fflonk" }) {
        for (const char *circuit : { "pub0", "pub1", "pub4", "sums" }) {
            const Fixture f = snarkjsFixture(dir, curveDir, curve, circuit, protocol);
            testAnyProtocol(f);
            testGroth16Functions(f);
        }

        const Fixture f = snarkjsFixture(dir, curveDir, curve, "pub4", protocol);
        testErrors(dir, curveDir, otherCurveDir, f);
        testArguments(f);
    }
}

} // namespace

int main(int argc, char **argv)
{
    if (argc != 2) {
        std::cerr << "Usage: test_prover_api <testdata directory>" << std::endl;
        return 2;
    }

    const std::string dir = argv[1];

    try {
#ifndef RAPIDSNARK_NO_BN254
        testCurve(dir, "bn254", "bn128", "bls12381",
                  groth16Fixture("bn254 groth16", dir + "/", "bn128"));
#endif
#ifndef RAPIDSNARK_NO_BLS12_381
        testCurve(dir, "bls12381", "bls12381", "bn254",
                  groth16Fixture("bls12381 groth16", dir + "/bls12381/circuits/snarkjs_multiplier/", "bls12381"));
#endif
    } catch (const std::exception &e) {
        std::cerr << "ERROR: " << e.what() << std::endl;
        return 1;
    }

    std::cout << g_checks << " checks, " << g_failures << " failed" << std::endl;
    return g_failures == 0 ? 0 : 1;
}
