#!/usr/bin/env bash
# Regenerates the BLS12-381 test fixture in testdata/bls12381 from circuit.circom.
# Needs circom (2.x) and snarkjs on PATH. The trusted setup is a throwaway
# single-contributor ceremony: fine for tests, never for production keys.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="$ROOT/testdata/bls12381"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

circom "$DATA/circuit.circom" --r1cs --wasm -p bls12381 -o "$WORK"

snarkjs powersoftau new bls12381 12 "$WORK/pot_0.ptau"
snarkjs powersoftau contribute "$WORK/pot_0.ptau" "$WORK/pot_1.ptau" --name=test -e="rapidsnark bls12381 test"
snarkjs powersoftau prepare phase2 "$WORK/pot_1.ptau" "$WORK/pot_final.ptau"

snarkjs groth16 setup "$WORK/circuit.r1cs" "$WORK/pot_final.ptau" "$WORK/circuit_0.zkey"
snarkjs zkey contribute "$WORK/circuit_0.zkey" "$DATA/circuit_final.zkey" --name=test -e="rapidsnark bls12381 test zkey"
snarkjs zkey export verificationkey "$DATA/circuit_final.zkey" "$DATA/verification_key.json"

cat > "$WORK/input.json" <<'EOF'
{"a": "12345678901234567890", "b": "98765432109876543210", "k": "31415926535897932384626433832795028841971"}
EOF
snarkjs wtns calculate "$WORK/circuit_js/circuit.wasm" "$WORK/input.json" "$DATA/witness.wtns"

# Sanity check that snarkjs itself accepts the fixture.
snarkjs groth16 prove "$DATA/circuit_final.zkey" "$DATA/witness.wtns" "$WORK/proof.json" "$WORK/public.json"
snarkjs groth16 verify "$DATA/verification_key.json" "$WORK/public.json" "$WORK/proof.json"
