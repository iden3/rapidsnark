#!/usr/bin/env bash
# End-to-end tests of BLS12-381 proving and verifying on the circuits in
# testdata/bls12381/circuits (snarkjs's, gnark's and arkworks' own Groth16 test
# circuits). Every proof is checked by both snarkjs and rapidsnark's verifier
# (the one next to the prover binary), which must agree.
#
# For every circuit:
#   - the proof verifies, and the public signals match what snarkjs outputs
#   - changing a public signal, or using wrong_public.json (arkworks), fails
#   - the same proof written another way (a coordinate plus q, a third
#     coordinate that is not 1), or with a point at infinity, is rejected, as
#     snarkjs 0.8.0 does
#   - a second proof of the same witness differs and also verifies
#   - bad_witness.wtns (gnark's failing inputs) yields a proof that does not verify
# And, like snarkjs's own tests, a witness from the wrong curve or of the wrong
# length is rejected. The BN254 test circuit goes through the same two verifiers.
#
# Usage: tools/test_bls12381.sh <prover binary> [snarkjs command]
#
# snarkjs must be 0.8.0 or later: earlier versions accept a proof with a
# coordinate out of range, and rapidsnark's verifier does not.
set -uo pipefail

PROVER="$1"
SNARKJS="${2:-snarkjs}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CIRCUITS="$ROOT/testdata/bls12381/circuits"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

passed=0
failed=0

ok()   { echo "ok   - $*"; passed=$((passed + 1)); }
fail() { echo "FAIL - $*"; failed=$((failed + 1)); }

VERIFIER="$(dirname "$PROVER")/verifier"

# Succeeds when the proof verifies. A verifier error, or snarkjs and
# rapidsnark disagreeing, is a failure of its own.
verifies() {   # <vkey> <public> <proof>
    $SNARKJS groth16 verify "$1" "$2" "$3" > "$WORK/verify.log" 2>&1
    local snarkjs=$?
    "$VERIFIER" "$1" "$2" "$3" > "$WORK/native_verify.log" 2>&1
    local native
    if grep -q "Result: Valid proof" "$WORK/native_verify.log"; then
        native=0
    elif grep -q "Result: Invalid proof" "$WORK/native_verify.log"; then
        native=1
    else
        fail "rapidsnark's verifier failed on $3 with $2: $(cat "$WORK/native_verify.log")"
        return 1
    fi
    if [ "$snarkjs" -ne "$native" ]; then
        fail "snarkjs (exit $snarkjs) and rapidsnark's verifier ($(cat "$WORK/native_verify.log")) disagree on $3 with $2"
    fi
    return "$snarkjs"
}

BN254_Q=21888242871839275222246405745257275088696311157297823662689037894645226208583
BLS12381_Q=4002409555221667393417789825735904156556882819939007885332058136124031650490837864442687629129015664037894272559787

# A proof has one accepted way of being written: affine points, [x, y, 1], with
# coordinates in [0, q). These are other ways of writing <dir>/proof.json, and
# the proof with each point replaced by the point at infinity, [0, 1, 0]. All
# must be rejected.
rejects_altered_proofs() {   # <name> <vkey> <dir> <q>
    node -e '
        const fs = require("fs");
        const [dir, q] = [process.argv[1], BigInt(process.argv[2])];
        const plusQ = (v) => (BigInt(v) + q).toString();
        const variants = {
            pi_a_x_plus_q: (p) => { p.pi_a[0] = plusQ(p.pi_a[0]); },
            pi_b_y_plus_q: (p) => { p.pi_b[1][1] = plusQ(p.pi_b[1][1]); },
            pi_c_y_plus_q: (p) => { p.pi_c[1] = plusQ(p.pi_c[1]); },
            pi_a_z_2:      (p) => { p.pi_a[2] = "2"; },
            pi_b_z_1_1:    (p) => { p.pi_b[2] = ["1", "1"]; },
            pi_b_z_1_neg0: (p) => { p.pi_b[2] = ["1", "-0"]; },
            pi_c_z_0:      (p) => { p.pi_c[2] = "0"; },
            pi_a_infinity: (p) => { p.pi_a = ["0", "1", "0"]; },
            pi_b_infinity: (p) => { p.pi_b = [["0", "0"], ["1", "0"], ["0", "0"]]; },
            pi_c_infinity: (p) => { p.pi_c = ["0", "1", "0"]; },
        };
        for (const [variant, alter] of Object.entries(variants)) {
            const p = JSON.parse(fs.readFileSync(`${dir}/proof.json`));
            alter(p);
            fs.writeFileSync(`${dir}/proof_${variant}.json`, JSON.stringify(p));
        }' "$3" "$4"

    local before=$failed
    local variant
    for variant in pi_a_x_plus_q pi_b_y_plus_q pi_c_y_plus_q pi_a_z_2 pi_b_z_1_1 pi_b_z_1_neg0 pi_c_z_0 \
                   pi_a_infinity pi_b_infinity pi_c_infinity; do
        if verifies "$2" "$3/public.json" "$3/proof_$variant.json"; then
            fail "$1: altered proof ($variant) verifies"
        fi
    done
    if [ "$failed" -eq "$before" ]; then
        ok "$1: the proof written another way, or with a point at infinity, is rejected"
    fi
}

for dir in "$CIRCUITS"/*/; do
    name="$(basename "$dir")"
    out="$WORK/$name"
    mkdir -p "$out"
    vkey="$dir/verification_key.json"

    if ! "$PROVER" "$dir/circuit_final.zkey" "$dir/witness.wtns" "$out/proof.json" "$out/public.json"; then
        fail "$name: prover failed"
        continue
    fi

    if verifies "$vkey" "$out/public.json" "$out/proof.json"; then
        ok "$name: proof verifies"
    else
        fail "$name: proof does not verify"
    fi

    $SNARKJS groth16 prove "$dir/circuit_final.zkey" "$dir/witness.wtns" "$out/sj_proof.json" "$out/sj_public.json" > /dev/null 2>&1
    if node -e 'const f=require("fs");const a=JSON.parse(f.readFileSync(process.argv[1])),b=JSON.parse(f.readFileSync(process.argv[2]));process.exit(JSON.stringify(a)===JSON.stringify(b)?0:1)' "$out/public.json" "$out/sj_public.json"; then
        ok "$name: public signals match snarkjs"
    else
        fail "$name: public signals differ from snarkjs: $(cat "$out/public.json") vs $(cat "$out/sj_public.json")"
    fi

    node -e 'const f=require("fs");const p=JSON.parse(f.readFileSync(process.argv[1]));p[0]=(BigInt(p[0])+1n).toString();f.writeFileSync(process.argv[2],JSON.stringify(p))' "$out/public.json" "$out/public_bad.json"
    if verifies "$vkey" "$out/public_bad.json" "$out/proof.json"; then
        fail "$name: proof verifies against a changed public signal"
    else
        ok "$name: changed public signal is rejected"
    fi

    if [ -f "$dir/wrong_public.json" ]; then
        if verifies "$vkey" "$dir/wrong_public.json" "$out/proof.json"; then
            fail "$name: proof verifies against wrong_public.json"
        else
            ok "$name: wrong_public.json is rejected"
        fi
    fi

    rejects_altered_proofs "$name" "$vkey" "$out" "$BLS12381_Q"

    "$PROVER" "$dir/circuit_final.zkey" "$dir/witness.wtns" "$out/proof2.json" "$out/public2.json"
    if cmp -s "$out/proof.json" "$out/proof2.json"; then
        fail "$name: two proofs of the same witness are identical (no blinding?)"
    elif verifies "$vkey" "$out/public2.json" "$out/proof2.json"; then
        ok "$name: second proof differs and verifies"
    else
        fail "$name: second proof does not verify"
    fi

    if [ -f "$dir/bad_witness.wtns" ]; then
        if ! "$PROVER" "$dir/circuit_final.zkey" "$dir/bad_witness.wtns" "$out/bad_proof.json" "$out/bad_public.json"; then
            fail "$name: prover failed on bad_witness.wtns"
        elif verifies "$vkey" "$out/bad_public.json" "$out/bad_proof.json"; then
            fail "$name: proof of an unsatisfying witness verifies"
        else
            ok "$name: proof of an unsatisfying witness does not verify"
        fi
    fi
done

# Expect the prover to refuse a zkey/witness pair, with a message containing $3.
rejects() {   # <zkey> <wtns> <message> <description>
    if "$PROVER" "$1" "$2" "$WORK/x_proof.json" "$WORK/x_public.json" > "$WORK/reject.log" 2>&1; then
        fail "$4: prover accepted it"
    elif grep -q "$3" "$WORK/reject.log"; then
        ok "$4"
    else
        fail "$4: unexpected error: $(cat "$WORK/reject.log")"
    fi
}

BN254_R=21888242871839275222246405745257275088548364400416034343698204186575808495617
BLS12381_R=52435875175126190479447740508185965837690552500527637822603658699938581184513

# Same length as the zkey's circuit, but the witness claims the other curve's field.
node "$ROOT/tools/wtns_patch.js" "$ROOT/testdata/witness.wtns" "$WORK/bn254_as_bls.wtns" --prime "$BLS12381_R"
# A prover built with USE_BN254=OFF refuses the BN254 zkey before it reads the
# witness (ctest's bn254_excluded_prover checks that), so there is nothing to
# test here.
"$PROVER" "$ROOT/testdata/circuit_final.zkey" "$WORK/bn254_as_bls.wtns" \
    "$WORK/x_proof.json" "$WORK/x_public.json" > "$WORK/bn254_probe.log" 2>&1
if grep -q "USE_BN254=OFF" "$WORK/bn254_probe.log"; then
    echo "skip - the BN254 checks: prover built with USE_BN254=OFF"
else
    rejects "$ROOT/testdata/circuit_final.zkey" "$WORK/bn254_as_bls.wtns" "different wtns curve" \
        "BN254 zkey rejects a BLS12-381 witness"

    # The two verifiers must agree on BN254 as well.
    out="$WORK/bn254"
    mkdir -p "$out"
    vkey="$ROOT/testdata/verification_key.json"
    if ! "$PROVER" "$ROOT/testdata/circuit_final.zkey" "$ROOT/testdata/witness.wtns" "$out/proof.json" "$out/public.json"; then
        fail "bn254: prover failed"
    else
        if verifies "$vkey" "$out/public.json" "$out/proof.json"; then
            ok "bn254: proof verifies"
        else
            fail "bn254: proof does not verify"
        fi
        rejects_altered_proofs "bn254" "$vkey" "$out" "$BN254_Q"
    fi
fi

node "$ROOT/tools/wtns_patch.js" "$CIRCUITS/snarkjs_multiplier/witness.wtns" "$WORK/bls_as_bn254.wtns" --prime "$BN254_R"
rejects "$CIRCUITS/snarkjs_multiplier/circuit_final.zkey" "$WORK/bls_as_bn254.wtns" "different wtns curve" \
    "BLS12-381 zkey rejects a BN254 witness"

rejects "$CIRCUITS/snarkjs_multiplier/circuit_final.zkey" "$CIRCUITS/cubic/witness.wtns" "Invalid witness length" \
    "BLS12-381 zkey rejects a witness of the wrong length"

echo "BLS12-381 end-to-end: $passed passed, $failed failed"
[ "$failed" -eq 0 ]
