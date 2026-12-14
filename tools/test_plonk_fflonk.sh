#!/usr/bin/env bash
# End-to-end tests of PLONK and FFLONK proving on the circuits in
# testdata/plonk_fflonk, on BN254 and BLS12-381. snarkjs checks every proof.
#
# For every protocol, curve and circuit:
#   - the proof verifies in snarkjs, and the public signals are snarkjs's
#   - a changed public signal is rejected
#   - a second proof of the same witness differs and also verifies
#   - bad_witness.wtns, which does not satisfy the circuit, is refused, and no
#     proof is written
#   - a witness of the other curve, or of the wrong length, is refused
#
# That the proofs are the ones snarkjs makes, given the same blinding values,
# is checked without snarkjs by ctest (test_plonk_fflonk_vectors).
#
# Usage: tools/test_plonk_fflonk.sh <prover binary> [snarkjs command]
#
# A curve left out of the prover's build is skipped.
set -uo pipefail

PROVER="$1"
SNARKJS="${2:-snarkjs}"
PROTOCOLS="plonk fflonk"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="$ROOT/testdata/plonk_fflonk"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

passed=0
failed=0

ok()   { echo "ok   - $*"; passed=$((passed + 1)); }
fail() { echo "FAIL - $*"; failed=$((failed + 1)); }

verifies() {   # <protocol> <vkey> <public> <proof>
    $SNARKJS "$1" verify "$2" "$3" "$4" > "$WORK/verify.log" 2>&1
}

# Expect the prover to refuse a zkey/witness pair with a message containing
# $3, and to write no proof.
rejects() {   # <zkey> <wtns> <message> <description>
    rm -f "$WORK/x_proof.json" "$WORK/x_public.json"
    if "$PROVER" "$1" "$2" "$WORK/x_proof.json" "$WORK/x_public.json" > "$WORK/reject.log" 2>&1; then
        fail "$4: prover accepted it"
    elif [ -e "$WORK/x_proof.json" ] || [ -e "$WORK/x_public.json" ]; then
        fail "$4: prover wrote a proof"
    elif grep -q "$3" "$WORK/reject.log"; then
        ok "$4"
    else
        fail "$4: unexpected error: $(cat "$WORK/reject.log")"
    fi
}

same_json() {   # <file> <file>
    node -e 'const f=require("fs");const a=JSON.parse(f.readFileSync(process.argv[1])),b=JSON.parse(f.readFileSync(process.argv[2]));process.exit(JSON.stringify(a)===JSON.stringify(b)?0:1)' "$1" "$2"
}

BN254_R=21888242871839275222246405745257275088548364400416034343698204186575808495617
BLS12381_R=52435875175126190479447740508185965837690552500527637822603658699938581184513

for protocol in $PROTOCOLS; do
for curve in bn254 bls12381; do
    if [ "$curve" = bn254 ]; then
        option=USE_BN254; other=bls12381; other_r=$BLS12381_R
    else
        option=USE_BLS12_381; other=bn254; other_r=$BN254_R
    fi

    "$PROVER" "$DATA/$curve/pub4/$protocol.zkey" "$DATA/$curve/pub4/witness.wtns" \
        "$WORK/probe_proof.json" "$WORK/probe_public.json" > "$WORK/probe.log" 2>&1
    if grep -q "$option=OFF" "$WORK/probe.log"; then
        echo "skip - $protocol $curve: prover built with $option=OFF"
        continue
    fi

    for dir in "$DATA/$curve"/*/; do
        circuit="$(basename "$dir")"
        name="$protocol $curve/$circuit"
        out="$WORK/$protocol/$curve/$circuit"
        mkdir -p "$out"
        zkey="$dir/$protocol.zkey"
        vkey="$dir/${protocol}_vkey.json"

        if ! "$PROVER" "$zkey" "$dir/witness.wtns" "$out/proof.json" "$out/public.json"; then
            fail "$name: prover failed"
            continue
        fi

        if verifies "$protocol" "$vkey" "$out/public.json" "$out/proof.json"; then
            ok "$name: proof verifies"
        else
            fail "$name: proof does not verify: $(cat "$WORK/verify.log")"
        fi

        # The public signals of snarkjs's own proofs.
        node -e 'const f=require("fs");f.writeFileSync(process.argv[2],JSON.stringify(JSON.parse(f.readFileSync(process.argv[1])).cases[0].publicSignals))' \
            "$dir/${protocol}_vectors.json" "$out/sj_public.json"
        if same_json "$out/public.json" "$out/sj_public.json"; then
            ok "$name: public signals match snarkjs"
        else
            fail "$name: public signals differ from snarkjs: $(cat "$out/public.json") vs $(cat "$out/sj_public.json")"
        fi

        if [ "$(cat "$out/sj_public.json")" != "[]" ]; then
            node -e 'const f=require("fs");const p=JSON.parse(f.readFileSync(process.argv[1]));p[0]=(BigInt(p[0])+1n).toString();f.writeFileSync(process.argv[2],JSON.stringify(p))' "$out/public.json" "$out/public_bad.json"
            if verifies "$protocol" "$vkey" "$out/public_bad.json" "$out/proof.json"; then
                fail "$name: proof verifies against a changed public signal"
            else
                ok "$name: changed public signal is rejected"
            fi
        fi

        "$PROVER" "$zkey" "$dir/witness.wtns" "$out/proof2.json" "$out/public2.json"
        if cmp -s "$out/proof.json" "$out/proof2.json"; then
            fail "$name: two proofs of the same witness are identical (no blinding?)"
        elif verifies "$protocol" "$vkey" "$out/public2.json" "$out/proof2.json"; then
            ok "$name: second proof differs and verifies"
        else
            fail "$name: second proof does not verify: $(cat "$WORK/verify.log")"
        fi

        rejects "$zkey" "$dir/bad_witness.wtns" "The witness does not satisfy the circuit" \
            "$name: a witness that does not satisfy the circuit is refused"

        # Same length as the circuit's witness, but claiming the other curve's field.
        node "$ROOT/tools/wtns_patch.js" "$dir/witness.wtns" "$out/other_curve.wtns" --prime "$other_r"
        rejects "$zkey" "$out/other_curve.wtns" "different wtns curve" \
            "$name: a witness of $other is refused"
    done

    rejects "$DATA/$curve/pub4/$protocol.zkey" "$DATA/$curve/sums/witness.wtns" "Invalid witness length" \
        "$protocol $curve: a witness of the wrong length is refused"
done
done

echo "PLONK and FFLONK end-to-end: $passed passed, $failed failed"
[ "$failed" -eq 0 ]
