#include <string>
#include <cstring>
#include <stdexcept>

#include <nlohmann/json.hpp>

#ifndef RAPIDSNARK_NO_BN254
#include <alt_bn128.hpp>
#endif
#ifndef RAPIDSNARK_NO_BLS12_381
#include <bls12_381.hpp>
#endif
#include "groth16.hpp"
#include "verifier.h"

using json = nlohmann::json;

template <typename Engine>
static Groth16::Proof<Engine>
parse_proof(const char *proof_str)
{
    Groth16::Proof<Engine> proof(Engine::engine);

    try {
        json proof_json = json::parse(proof_str);

        std::string protocol = proof_json["protocol"].template get<std::string>();

        if (protocol != "groth16") {
            throw std::invalid_argument("invalid proof data");
        }

        proof.fromJson(proof_json);

    } catch(...) {
        throw std::invalid_argument("invalid proof data") ;
    }

    return proof;
}

// Whether a decimal public input is a field element, in [0, r). Like snarkjs,
// a proof with other inputs is not valid: it would verify against both x and
// x + r.
template <typename Engine>
static bool
is_field_element(const std::string &decimal)
{
    mpz_t value, max;
    mpz_init(value);
    if (mpz_set_str(value, decimal.c_str(), 10) != 0) {
        mpz_clear(value);
        throw std::invalid_argument("invalid inputs data");
    }
    mpz_init(max);
    Engine::engine.fr.toMpz(max, Engine::engine.fr.negOne());

    const bool in_field = mpz_sgn(value) >= 0 && mpz_cmp(value, max) <= 0;

    mpz_clear(max);
    mpz_clear(value);
    return in_field;
}

template <typename Engine>
static std::vector<typename Engine::FrElement>
parse_inputs(const char *inputs_str, bool &all_in_field)
{
    std::vector<typename Engine::FrElement> inputs;
    all_in_field = true;

    try {
        json inputs_json = json::parse(inputs_str);

        auto inputs_str_vec = inputs_json.template get<std::vector<std::string>>();

        if (inputs_str_vec.empty()) {
            throw std::invalid_argument("invalid inputs data");
        }

        inputs.reserve(inputs_str_vec.size());

        for (const auto& elem: inputs_str_vec) {
            typename Engine::FrElement aux;

            all_in_field = all_in_field && is_field_element<Engine>(elem);
            Engine::engine.fr.fromString(aux, elem);
            inputs.push_back(aux);
        }

    } catch(...) {
        throw std::invalid_argument("invalid inputs data") ;
    }

    return inputs;
}

// The key's JSON and the curve it names.
static json
parse_key_json(const char *key_str, std::string &curve)
{
    try {
        json key_json = json::parse(key_str);

        auto protocol = key_json["protocol"].template get<std::string>();
        curve = key_json["curve"].template get<std::string>();
        key_json["nPublic"].template get<int64_t>();

        if (protocol != "groth16") {
            throw std::invalid_argument("invalid verification key data");
        }

        return key_json;

    } catch(...) {
        throw std::invalid_argument("invalid verification key data");
    }
}

template <typename Engine>
static Groth16::VerificationKey<Engine>
parse_key(const json &key_json)
{
    Groth16::VerificationKey<Engine> key(Engine::engine);

    try {
        key.fromJson(key_json);

        if (key.IC.empty()) {
            throw std::invalid_argument("invalid verification key data");
        }

    } catch(...) {
        throw std::invalid_argument("invalid verification key data");
    }

    return key;
}

template <typename Engine>
static bool
verify_on_curve(const json &key_json, const char *proof, const char *inputs)
{
    auto key_value = parse_key<Engine>(key_json);
    auto proof_value = parse_proof<Engine>(proof);
    bool inputs_in_field;
    auto inputs_value = parse_inputs<Engine>(inputs, inputs_in_field);

    if (!inputs_in_field) {
        return false;
    }

    Groth16::Verifier<Engine> verifier;

    return verifier.verify(proof_value, inputs_value, key_value);
}

int
groth16_verify(const char    *proof,
               const char    *inputs,
               const char    *verification_key,
               char          *error_msg,
               unsigned long  error_msg_maxsize)
{
    try {

        // The key goes first: it names the curve, and the proof and inputs
        // can only be parsed once the curve is known.
        std::string curve;
        json key_json = parse_key_json(verification_key, curve);

        bool valid;

        if (curve == "bn128") {
#ifndef RAPIDSNARK_NO_BN254
            valid = verify_on_curve<AltBn128::Engine>(key_json, proof, inputs);
#else
            throw std::invalid_argument("verification key curve 'bn128' is not supported: "
                                        "rapidsnark was built with USE_BN254=OFF");
#endif
        } else if (curve == "bls12381") {
#ifndef RAPIDSNARK_NO_BLS12_381
            valid = verify_on_curve<Bls12381::Engine>(key_json, proof, inputs);
#else
            throw std::invalid_argument("verification key curve 'bls12381' is not supported: "
                                        "rapidsnark was built with USE_BLS12_381=OFF");
#endif
        } else {
            throw std::invalid_argument("verification key curve '" + curve + "' is not supported "
                                        "(only bn128 and bls12381 are)");
        }

        return valid ? VERIFIER_VALID_PROOF : VERIFIER_INVALID_PROOF;

    } catch (std::exception& e) {

        if (error_msg) {
            strncpy(error_msg, e.what(), error_msg_maxsize);
        }
        return VERIFIER_ERROR;

    } catch (std::exception *e) {

        if (error_msg) {
            strncpy(error_msg, e->what(), error_msg_maxsize);
        }
        delete e;
        return VERIFIER_ERROR;

    } catch (...) {
        if (error_msg) {
            strncpy(error_msg, "unknown error", error_msg_maxsize);
        }
        return VERIFIER_ERROR;
    }

    return VERIFIER_INVALID_PROOF;
}
