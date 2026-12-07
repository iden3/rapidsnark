#!/usr/bin/env node
// Derives two proofs the verifier must reject from a valid BLS12-381 proof:
//
//   proof_not_in_subgroup.json  pi_a + T, with T = (0, 2) a point of order 3
//                               on y^2 = x^3 + 4. e(T, B) = 1 for B in G2, so
//                               the pairing check still passes; only the
//                               subgroup check rejects it.
//   public_not_reduced.json     the first public signal plus r, the same field
//                               element written out of range.
//
//   node tools/bls12381_invalid_proof.js <circuit dir>
"use strict";
const fs = require("fs");
const path = require("path");

const P = 0x1a0111ea397fe69a4b1ba7b6434bacd764774b84f38512bf6730d2a0f6b0f6241eabfffeb153ffffb9feffffffffaaabn;
const R = 0x73eda753299d7d483339d80809a1d80553bda402fffe5bfeffffffff00000001n;

const mod = (a) => ((a % P) + P) % P;

function inv(a) {
    let [r, newR, t, newT] = [P, mod(a), 0n, 1n];
    while (newR !== 0n) {
        const q = r / newR;
        [r, newR] = [newR, r - q * newR];
        [t, newT] = [newT, t - q * newT];
    }
    return mod(t);
}

// Affine addition on y^2 = x^3 + 4 for distinct x.
function add([x1, y1], [x2, y2]) {
    if (x1 === x2) throw new Error("points share an x coordinate");
    const l = mod((y2 - y1) * inv(x2 - x1));
    const x3 = mod(l * l - x1 - x2);
    return [x3, mod(l * (x1 - x3) - y1)];
}

const dir = process.argv[2];
if (!dir) {
    console.error("usage: bls12381_invalid_proof.js <circuit dir>");
    process.exit(1);
}

const proof = JSON.parse(fs.readFileSync(path.join(dir, "proof.json")));
const a = add([BigInt(proof.pi_a[0]), BigInt(proof.pi_a[1])], [0n, 2n]);
proof.pi_a = [a[0].toString(), a[1].toString(), "1"];
fs.writeFileSync(path.join(dir, "proof_not_in_subgroup.json"), JSON.stringify(proof, null, 1) + "\n");

const pub = JSON.parse(fs.readFileSync(path.join(dir, "public.json")));
pub[0] = (BigInt(pub[0]) + R).toString();
fs.writeFileSync(path.join(dir, "public_not_reduced.json"), JSON.stringify(pub, null, 1) + "\n");
