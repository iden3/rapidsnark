#!/usr/bin/env node
// Makes the reference proofs that rapidsnark's PLONK and FFLONK provers are
// compared with: proofs made by snarkjs with known blinding values.
//
//   gen_proof_vectors.mjs <snarkjs dir> <plonk|fflonk> <zkey> <wtns> <out.json> [<bad wtns>]
//
// <snarkjs dir> is an installed snarkjs package (the directory holding its
// main.js). The provers draw their blinding values from Fr.random(); this
// script replaces that function, in memory only, with one that hands out the
// values of each case below. With the same values rapidsnark must produce the
// same proof, byte for byte.
//
// For each case the output holds the blinding values as snarkjs's Fr.random()
// returned them (integers below r), the challenges in the order the prover
// derived them, the proof and the public signals. With <bad wtns>, a witness
// that does not satisfy the circuit, it also records the error snarkjs gives.
import crypto from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";

const [snarkjsDir, protocol, zkeyFile, wtnsFile, outFile, badWtnsFile] = process.argv.slice(2);
if (!outFile || !["plonk", "fflonk"].includes(protocol)) {
    console.error("usage: gen_proof_vectors.mjs <snarkjs dir> <plonk|fflonk> <zkey> <wtns> <out.json> [<bad wtns>]");
    process.exit(2);
}

const load = (file) => import(pathToFileURL(path.resolve(snarkjsDir, file)).href);
const snarkjs = await load("main.js");
const { Keccak256Transcript } = await load("src/Keccak256Transcript.js");
const version = JSON.parse(fs.readFileSync(path.resolve(snarkjsDir, "package.json"), "utf8")).version;

// Number of Fr.random() calls of each prover, and the names of its challenges
// in the order it derives them.
const N_BLINDING = { plonk: 11, fflonk: 9 };
const CHALLENGES = {
    plonk: ["beta", "gamma", "alpha", "xi", "v"],
    fflonk: ["beta", "gamma", "xiSeed", "alpha", "y"],
};

const options = { singleThread: true };
const vkey = await snarkjs.zKey.exportVerificationKey(zkeyFile);
const curve = await snarkjs.curves.getCurveFromName(vkey.curve, options);
const Fr = curve.Fr;
const r = curve.r;

// Fr.random() returns the integer as little-endian bytes.
function toBuffer(v) {
    const buff = new Uint8Array(Fr.n8);
    for (let i = 0; i < Fr.n8; i++) {
        buff[i] = Number((v >> BigInt(8 * i)) & 0xffn);
    }
    return buff;
}

function seeded(i) {
    const hash = crypto.createHash("sha512").update(`rapidsnark ${protocol} blinding ${i}`).digest("hex");
    return BigInt("0x" + hash) % r;
}

const nBlinding = N_BLINDING[protocol];
const sets = {
    seeded: Array.from({ length: nBlinding }, (_, i) => seeded(i)),
    zero: Array.from({ length: nBlinding }, () => 0n),
    max: Array.from({ length: nBlinding }, () => r - 1n),
};

// The hooks: blinding values handed out, challenges recorded.
let pending = [];
let nRandomCalls = 0;
let challenges = [];

const frPrototype = Object.getPrototypeOf(Fr);
frPrototype.random = function () {
    nRandomCalls++;
    if (pending.length == 0) throw new Error("the prover asked for more blinding values than expected");
    return toBuffer(pending.shift());
};

const getChallenge = Keccak256Transcript.prototype.getChallenge;
Keccak256Transcript.prototype.getChallenge = function () {
    const challenge = getChallenge.call(this);
    challenges.push(Fr.toString(challenge));
    return challenge;
};

async function prove(blinding, witness) {
    pending = blinding.slice();
    nRandomCalls = 0;
    challenges = [];
    const res = await snarkjs[protocol].prove(zkeyFile, witness, undefined, options);
    if (nRandomCalls != nBlinding || pending.length != 0) {
        throw new Error(`the prover asked for ${nRandomCalls} blinding values, expected ${nBlinding}`);
    }
    if (challenges.length != CHALLENGES[protocol].length) {
        throw new Error(`the prover derived ${challenges.length} challenges, expected ${CHALLENGES[protocol].length}`);
    }
    const named = {};
    CHALLENGES[protocol].forEach((name, i) => { named[name] = challenges[i]; });
    return { challenges: named, proof: res.proof, publicSignals: res.publicSignals };
}

const out = { protocol, curve: vkey.curve, snarkjs: version, cases: [] };

for (const [name, blinding] of Object.entries(sets)) {
    const res = await prove(blinding, wtnsFile);
    const again = await prove(blinding, wtnsFile);
    if (JSON.stringify(res) != JSON.stringify(again)) {
        throw new Error(`${name}: two runs with the same blinding values gave different proofs`);
    }
    if (!await snarkjs[protocol].verify(vkey, res.publicSignals, res.proof)) {
        throw new Error(`${name}: snarkjs does not verify its own proof`);
    }
    out.cases.push({ name, blinding: blinding.map((v) => v.toString()), ...res });
}

if (out.cases[0].proof && JSON.stringify(out.cases[0].proof) == JSON.stringify(out.cases[1].proof)) {
    throw new Error("the blinding values did not change the proof: the hook is not in effect");
}

if (badWtnsFile) {
    try {
        await prove(sets.seeded, badWtnsFile);
    } catch (err) {
        out.badWitnessError = err.message;
    }
    if (!out.badWitnessError) {
        throw new Error("snarkjs proved a witness that does not satisfy the circuit");
    }
}

fs.writeFileSync(outFile, JSON.stringify(out, null, 1) + "\n");
await curve.terminate();
process.exit(0);
