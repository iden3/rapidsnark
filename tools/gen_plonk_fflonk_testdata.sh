#!/usr/bin/env bash
# Regenerates the PLONK and FFLONK prover fixtures in testdata/plonk_fflonk.
#
# usage: tools/gen_plonk_fflonk_testdata.sh [protocol ...]      (default: plonk)
#
# Each directory in testdata/plonk_fflonk/circuits holds circuit.circom and
# input.json. For each of them and for each curve (bn254, bls12381) this writes,
# in testdata/plonk_fflonk/<curve>/<circuit>:
#
#   witness.wtns             the witness of input.json
#   bad_witness.wtns         the same with its last signal changed, so it does
#                            not satisfy the circuit
#   <protocol>.zkey          the proving key
#   <protocol>_vkey.json     the verification key
#   <protocol>_vectors.json  snarkjs's proofs with known blinding values
#                            (tools/gen_proof_vectors.mjs)
#
# Needs circom (2.x), node and npm on PATH. snarkjs is installed from npm into
# a temporary directory, or taken from SNARKJS_DIR, an installed snarkjs
# package. The fixtures in the repository were made with snarkjs 0.8.0 and
# circom 2.2.3.
#
# The powers of tau are a throwaway single-contributor ceremony: fine for
# tests, never for production keys. They are made anew on every run, so every
# key and every reference proof changes when this script is run again.
set -euo pipefail

SNARKJS_VERSION=0.8.0
PTAU_POWER=10

if [ "$#" -gt 0 ]; then PROTOCOLS=("$@"); else PROTOCOLS=(plonk); fi

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="$ROOT/testdata/plonk_fflonk"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

if [ -z "${SNARKJS_DIR:-}" ]; then
    npm install --prefix "$WORK/npm" --no-audit --no-fund "snarkjs@$SNARKJS_VERSION" > /dev/null
    SNARKJS_DIR="$WORK/npm/node_modules/snarkjs"
fi
snarkjs() { node "$SNARKJS_DIR/build/cli.cjs" "$@"; }

# <directory> <circom prime and snarkjs curve name>
for curve in "bn254 bn128" "bls12381 bls12381"; do
    read -r curveDir curveName <<< "$curve"

    ptau="$WORK/$curveDir.ptau"
    snarkjs powersoftau new "$curveName" "$PTAU_POWER" "$WORK/pot_0.ptau"
    snarkjs powersoftau contribute "$WORK/pot_0.ptau" "$WORK/pot_1.ptau" --name=test -e="rapidsnark $curveDir test"
    snarkjs powersoftau prepare phase2 "$WORK/pot_1.ptau" "$ptau"

    for dir in "$DATA"/circuits/*/; do
        name="$(basename "$dir")"
        build="$WORK/$curveDir/$name"
        out="$DATA/$curveDir/$name"
        mkdir -p "$build" "$out"

        circom "$dir/circuit.circom" --r1cs --wasm -p "$curveName" -o "$build"

        snarkjs wtns calculate "$build/circuit_js/circuit.wasm" "$dir/input.json" "$out/witness.wtns"
        snarkjs wtns check "$build/circuit.r1cs" "$out/witness.wtns"

        last=$(node -e 'const b = require("fs").readFileSync(process.argv[1]);
                        console.log(b.readUInt32LE(28 + b.readUInt32LE(24)) - 1)' "$out/witness.wtns")
        node "$ROOT/tools/wtns_patch.js" "$out/witness.wtns" "$out/bad_witness.wtns" "$last=12345"
        if snarkjs wtns check "$build/circuit.r1cs" "$out/bad_witness.wtns"; then
            echo "$curveDir/$name: bad_witness.wtns satisfies the circuit" >&2
            exit 1
        fi

        for protocol in "${PROTOCOLS[@]}"; do
            snarkjs "$protocol" setup "$build/circuit.r1cs" "$ptau" "$out/$protocol.zkey"
            snarkjs zkey export verificationkey "$out/$protocol.zkey" "$out/${protocol}_vkey.json"
            node "$ROOT/tools/gen_proof_vectors.mjs" "$SNARKJS_DIR" "$protocol" "$out/$protocol.zkey" \
                "$out/witness.wtns" "$out/${protocol}_vectors.json" "$out/bad_witness.wtns"
        done
    done
done
