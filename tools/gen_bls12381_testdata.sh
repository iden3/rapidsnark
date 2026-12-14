#!/usr/bin/env bash
# Regenerates the BLS12-381 prover fixtures in testdata/bls12381/circuits.
#
# Each circuit directory holds circuit.circom and input.json, and optionally:
#   circom.flags     extra circom flags
#   bad_input.json   a valid input whose witness becomes the "bad" witness ...
#   bad_public.json  ... once its public signals are replaced with these values,
#                    so every constraint holds except the ones tying the public
#                    signals to the rest (gnark's bad-witness cases).
#
# Outputs: circuit_final.zkey, verification_key.json, witness.wtns, snarkjs's
# own proof of it (proof.json, public.json) and, with bad_input.json,
# bad_witness.wtns. For repeated_mul also proof_not_in_subgroup.json and
# public_not_reduced.json (tools/bls12381_invalid_proof.js).
#
# Needs circom (2.x) and node on PATH, and snarkjs: the command in SNARKJS, or
# snarkjs on PATH. The fixtures in the repository were made with
#
#   SNARKJS="npx -y snarkjs@0.8.0" tools/gen_bls12381_testdata.sh
#
# The trusted setup is a throwaway single-contributor ceremony: fine for tests,
# never for production keys.
set -euo pipefail

SNARKJS="${SNARKJS:-snarkjs}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CIRCUITS="$ROOT/testdata/bls12381/circuits"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

$SNARKJS powersoftau new bls12381 12 "$WORK/pot_0.ptau"
$SNARKJS powersoftau contribute "$WORK/pot_0.ptau" "$WORK/pot_1.ptau" --name=test -e="rapidsnark bls12381 test"
$SNARKJS powersoftau prepare phase2 "$WORK/pot_1.ptau" "$WORK/pot_final.ptau"

for dir in "$CIRCUITS"/*/; do
    name="$(basename "$dir")"
    out="$WORK/$name"
    mkdir -p "$out"
    flags=""
    [ -f "$dir/circom.flags" ] && flags="$(cat "$dir/circom.flags")"

    # shellcheck disable=SC2086
    circom "$dir/circuit.circom" --r1cs --wasm -p bls12381 $flags -o "$out"

    $SNARKJS groth16 setup "$out/circuit.r1cs" "$WORK/pot_final.ptau" "$out/circuit_0.zkey"
    $SNARKJS zkey contribute "$out/circuit_0.zkey" "$dir/circuit_final.zkey" --name=test -e="rapidsnark $name"
    $SNARKJS zkey export verificationkey "$dir/circuit_final.zkey" "$dir/verification_key.json"

    $SNARKJS wtns calculate "$out/circuit_js/circuit.wasm" "$dir/input.json" "$dir/witness.wtns"
    $SNARKJS wtns check "$out/circuit.r1cs" "$dir/witness.wtns"

    if [ -f "$dir/bad_input.json" ]; then
        $SNARKJS wtns calculate "$out/circuit_js/circuit.wasm" "$dir/bad_input.json" "$out/bad_base.wtns"
        node "$ROOT/tools/wtns_patch.js" "$out/bad_base.wtns" "$dir/bad_witness.wtns" --public "$dir/bad_public.json"
        if $SNARKJS wtns check "$out/circuit.r1cs" "$dir/bad_witness.wtns"; then
            echo "$name: bad_witness.wtns satisfies the circuit" >&2
            exit 1
        fi
    fi

    # snarkjs's proof, which rapidsnark's verifier is tested against.
    $SNARKJS groth16 prove "$dir/circuit_final.zkey" "$dir/witness.wtns" "$dir/proof.json" "$dir/public.json"
    $SNARKJS groth16 verify "$dir/verification_key.json" "$dir/public.json" "$dir/proof.json"
done

node "$ROOT/tools/bls12381_invalid_proof.js" "$CIRCUITS/repeated_mul"
