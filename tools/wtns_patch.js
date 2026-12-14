#!/usr/bin/env node
// Rewrites values in a circom/snarkjs .wtns file, for building negative test cases.
//
//   wtns_patch.js <in.wtns> <out.wtns> [--prime <decimal>] [--public <public.json>] [<index>=<value> ...]
//
//   --prime     replace the field prime in the header (same byte width), to fake
//               a witness from another curve
//   --public    overwrite the public signals (witness indices 1..n) with the
//               decimal strings of a JSON array
//   index=value overwrite one witness value
//
// Values are written as little-endian integers, the .wtns encoding.
"use strict";
const fs = require("fs");

function usage() {
    console.error("usage: wtns_patch.js <in.wtns> <out.wtns> [--prime <p>] [--public <file>] [<index>=<value> ...]");
    process.exit(2);
}

const args = process.argv.slice(2);
if (args.length < 2) usage();
const [inFile, outFile] = args;

const buf = Buffer.from(fs.readFileSync(inFile));
if (buf.toString("ascii", 0, 4) !== "wtns") {
    throw new Error(`${inFile} is not a wtns file`);
}

// Locate the sections: header (1) and witness values (2).
const nSections = buf.readUInt32LE(8);
const sections = {};
let pos = 12;
for (let i = 0; i < nSections; i++) {
    const id = buf.readUInt32LE(pos);
    const size = Number(buf.readBigUInt64LE(pos + 4));
    sections[id] = { start: pos + 12, size };
    pos += 12 + size;
}
if (!sections[1] || !sections[2]) {
    throw new Error(`${inFile} has no header or witness section`);
}

const n8 = buf.readUInt32LE(sections[1].start);
const primeOffset = sections[1].start + 4;
const nWitness = buf.readUInt32LE(primeOffset + n8);

function writeLE(offset, value) {
    let v = BigInt(value);
    if (v < 0n) throw new Error(`negative value ${value}`);
    for (let i = 0; i < n8; i++) {
        buf[offset + i] = Number(v & 0xffn);
        v >>= 8n;
    }
    if (v !== 0n) throw new Error(`value ${value} does not fit in ${n8} bytes`);
}

function setWitness(index, value) {
    if (index < 0 || index >= nWitness) {
        throw new Error(`witness index ${index} out of range (0..${nWitness - 1})`);
    }
    writeLE(sections[2].start + index * n8, value);
}

for (let i = 2; i < args.length; i++) {
    const a = args[i];
    if (a === "--prime") {
        writeLE(primeOffset, args[++i]);
    } else if (a === "--public") {
        const values = JSON.parse(fs.readFileSync(args[++i]));
        values.forEach((v, k) => setWitness(k + 1, v));
    } else if (/^\d+=\d+$/.test(a)) {
        const [index, value] = a.split("=");
        setWitness(Number(index), value);
    } else {
        usage();
    }
}

fs.writeFileSync(outFile, buf);
