#include <string>
#include <vector>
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

// Whether text is a decimal number: digits, with an optional minus sign.
// mpz_set_str would also take white space, anywhere in the text.
static bool
is_decimal(const std::string &text)
{
    const size_t first = (!text.empty() && text[0] == '-') ? 1 : 0;

    return text.size() > first
        && text.find_first_not_of("0123456789", first) == std::string::npos;
}

// What the verifier needs to know about a coefficient of a proof coordinate.
enum class Coef { Zero, One, Other, NotReduced };

// NotReduced unless the number is in [0, q). The field reduces what it parses,
// so x + q would read as x.
template <typename Engine>
static Coef
classify_coef(const std::string &decimal)
{
    if (!is_decimal(decimal)) {
        throw std::invalid_argument("invalid proof data");
    }

    // Negative, or -0, which is 0 written another way.
    if (decimal[0] == '-') {
        return Coef::NotReduced;
    }

    mpz_t value, max;
    mpz_init_set_str(value, decimal.c_str(), 10);
    mpz_init(max);
    Engine::engine.f1.toMpz(max, Engine::engine.f1.negOne());

    Coef coef;

    if (mpz_cmp(value, max) > 0) {
        coef = Coef::NotReduced;
    } else if (mpz_cmp_ui(value, 0) == 0) {
        coef = Coef::Zero;
    } else if (mpz_cmp_ui(value, 1) == 0) {
        coef = Coef::One;
    } else {
        coef = Coef::Other;
    }

    mpz_clear(max);
    mpz_clear(value);
    return coef;
}

// How a point of a proof is written.
enum class PointForm { Affine, Infinity, NotCanonical };

// Like snarkjs, the verifier accepts one way of writing each point of a proof:
// [x, y, 1] with x and y in [0, q), or [0, 1, 0] for the point at infinity.
// Otherwise the same proof could be written in many ways, all of them valid.
// A coordinate is one decimal string in G1 (n_coefs 1) and two in G2.
template <typename Engine>
static PointForm
point_form(const json &point, size_t n_coefs)
{
    if (!point.is_array() || point.size() != 3) {
        throw std::invalid_argument("invalid proof data");
    }

    Coef coordinates[3];

    for (size_t i = 0; i < 3; i++) {
        std::vector<std::string> coefs;

        if (n_coefs == 1) {
            coefs.push_back(point[i].template get<std::string>());
        } else {
            coefs = point[i].template get<std::vector<std::string>>();
        }

        if (coefs.size() != n_coefs) {
            throw std::invalid_argument("invalid proof data");
        }

        // The coordinate is 0 or 1 when its first coefficient is and the
        // others are 0.
        coordinates[i] = classify_coef<Engine>(coefs[0]);

        if (coordinates[i] == Coef::NotReduced) {
            return PointForm::NotCanonical;
        }

        for (size_t j = 1; j < n_coefs; j++) {
            const Coef coef = classify_coef<Engine>(coefs[j]);

            if (coef == Coef::NotReduced) {
                return PointForm::NotCanonical;
            }
            if (coef != Coef::Zero) {
                coordinates[i] = Coef::Other;
            }
        }
    }

    if (coordinates[2] == Coef::One) {
        return PointForm::Affine;
    }

    if (coordinates[2] == Coef::Zero && coordinates[0] == Coef::Zero && coordinates[1] == Coef::One) {
        return PointForm::Infinity;
    }

    return PointForm::NotCanonical;
}

// canonical is false, and the proof is not to be used, when one of its points
// is not written the one way the verifier accepts.
template <typename Engine>
static Groth16::Proof<Engine>
parse_proof(const char *proof_str, bool &canonical)
{
    Engine &E = Engine::engine;
    Groth16::Proof<Engine> proof(E);

    try {
        json proof_json = json::parse(proof_str);

        std::string protocol = proof_json["protocol"].template get<std::string>();

        if (protocol != "groth16") {
            throw std::invalid_argument("invalid proof data");
        }

        const PointForm a = point_form<Engine>(proof_json["pi_a"], 1);
        const PointForm b = point_form<Engine>(proof_json["pi_b"], 2);
        const PointForm c = point_form<Engine>(proof_json["pi_c"], 1);

        canonical = a != PointForm::NotCanonical
                 && b != PointForm::NotCanonical
                 && c != PointForm::NotCanonical;

        proof.fromJson(proof_json);

        // fromJson reads x and y, and [0, 1, 0] is not the affine point (0, 1).
        if (a == PointForm::Infinity) E.g1.copy(proof.A, E.g1.zeroAffine());
        if (b == PointForm::Infinity) E.g2.copy(proof.B, E.g2.zeroAffine());
        if (c == PointForm::Infinity) E.g1.copy(proof.C, E.g1.zeroAffine());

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
    if (!is_decimal(decimal)) {
        throw std::invalid_argument("invalid inputs data");
    }

    // Negative, or -0, which is 0 written another way.
    if (decimal[0] == '-') {
        return false;
    }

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
    bool proof_canonical;
    auto proof_value = parse_proof<Engine>(proof, proof_canonical);
    bool inputs_in_field;
    auto inputs_value = parse_inputs<Engine>(inputs, inputs_in_field);

    if (!proof_canonical || !inputs_in_field) {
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
