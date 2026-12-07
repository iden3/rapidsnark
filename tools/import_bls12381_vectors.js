#!/usr/bin/env node
// Copies the published BLS12-381 group test vectors into testdata/bls12381/vectors.
//
//   node tools/import_bls12381_vectors.js <eip-2537 assets dir> <ark-bls12-381 src/curves/tests dir>
//
// EIP-2537 (ethereum/EIPs assets/eip-2537): add, mul and pairing files are
// copied whole.
// The MSM files are 10 MB, almost all of it one random "discount_table" series
// with one case per size from 1 to 149 pairs; we keep every hand-written edge
// case plus the series sizes in MSM_SIZES.
//
// zkcrypto/arkworks: the uncompressed k*G vectors (k = 0..999) are copied whole.
"use strict";
const fs = require("fs");
const path = require("path");

const [eipDir, arkDir] = process.argv.slice(2);
if (!eipDir || !arkDir) {
    console.error("usage: import_bls12381_vectors.js <eip-2537 dir> <ark-bls12-381 tests dir>");
    process.exit(1);
}

const out = path.join(__dirname, "..", "testdata", "bls12381", "vectors");
fs.mkdirSync(path.join(out, "eip2537"), { recursive: true });
fs.mkdirSync(path.join(out, "zkcrypto"), { recursive: true });

const MSM_SIZES = new Set([...Array.from({ length: 16 }, (_, i) => i + 1), 32, 64, 128, 149]);

for (const f of ["add_G1_bls.json", "add_G2_bls.json", "mul_G1_bls.json", "mul_G2_bls.json",
                 "pairing_check_bls.json", "fail-pairing_check_bls.json"]) {
    fs.copyFileSync(path.join(eipDir, f), path.join(out, "eip2537", f));
}

for (const [f, pairBytes] of [["msm_G1_bls.json", 160], ["msm_G2_bls.json", 288]]) {
    const all = JSON.parse(fs.readFileSync(path.join(eipDir, f)));
    const kept = all.filter((v) =>
        !v.Name.includes("discount_table") || MSM_SIZES.has(v.Input.length / 2 / pairBytes));
    fs.writeFileSync(path.join(out, "eip2537", f), JSON.stringify(kept, null, 2) + "\n");
    console.log(`${f}: kept ${kept.length} of ${all.length} cases`);
}

for (const f of ["g1_uncompressed_valid_test_vectors.dat", "g2_uncompressed_valid_test_vectors.dat"]) {
    fs.copyFileSync(path.join(arkDir, f), path.join(out, "zkcrypto", f));
}
