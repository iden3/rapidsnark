#!/usr/bin/env bash
# End-to-end check of BLS12-381 proving: rapidsnark proves the fixture in
# testdata/bls12381, snarkjs verifies the proof, and a tampered public input
# must be rejected. rapidsnark has no BLS12-381 verifier yet, hence snarkjs.
#
# Usage: tools/test_bls12381.sh <prover binary> [snarkjs command]
set -euo pipefail

PROVER="$1"
SNARKJS="${2:-snarkjs}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="$ROOT/testdata/bls12381"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

"$PROVER" "$DATA/circuit_final.zkey" "$DATA/witness.wtns" "$WORK/proof.json" "$WORK/public.json"

$SNARKJS groth16 verify "$DATA/verification_key.json" "$WORK/public.json" "$WORK/proof.json"

# Change the first public signal; the proof must no longer verify.
node -e '
const fs = require("fs");
const pub = JSON.parse(fs.readFileSync(process.argv[1]));
pub[0] = (BigInt(pub[0]) + 1n).toString();
fs.writeFileSync(process.argv[2], JSON.stringify(pub));
' "$WORK/public.json" "$WORK/public_bad.json"

if $SNARKJS groth16 verify "$DATA/verification_key.json" "$WORK/public_bad.json" "$WORK/proof.json"; then
    echo "FAIL: proof verified against tampered public signals" >&2
    exit 1
fi

echo "BLS12-381 end-to-end test passed"
