# BLS12-381 test vectors

Published vectors that `src/test_bls12_381_vectors.cpp` (ctest `bls12_381_vectors`)
checks rapidsnark's BLS12-381 G1/G2 arithmetic and pairing against. They are
imported with `tools/import_bls12381_vectors.js`.

## eip2537/

From [EIP-2537](https://eips.ethereum.org/EIPS/eip-2537) (BLS12-381 precompiles),
`assets/eip-2537/` in [ethereum/EIPs](https://github.com/ethereum/EIPs) at commit
`b7d5b74681ef9605e315c39f0fa330dd8c2f0aee` (retrieved 2026-12-07). License: CC0.
The same vectors ship with go-ethereum and the other Ethereum client test suites.

| File | Operation | Cases |
|---|---|---|
| `add_G1_bls.json`, `add_G2_bls.json` | point addition | 9 + 9, complete |
| `mul_G1_bls.json`, `mul_G2_bls.json` | scalar multiplication | 11 + 11, complete |
| `msm_G1_bls.json`, `msm_G2_bls.json` | multi-scalar multiplication | 34 + 35, subset |
| `pairing_check_bls.json` | pairing check (product of pairings = 1) | 15, complete |
| `fail-pairing_check_bls.json` | pairing inputs the precompile must reject | 25, complete |

The upstream MSM files are 10 MB, almost all of it one series of random cases
(`*_discount_table_N`, one per size from 1 to 149 pairs). The subset keeps every
hand-written case (points at infinity, zero and one scalars, scalars at or above
the group order) and the series sizes 1-16, 32, 64, 128 and 149.

Of the 25 rejected pairing inputs, the test uses the 14 with a point off the
curve or outside the prime-order subgroup; the others are byte-encoding errors
that JSON proofs cannot contain.

Encoding: base field elements are 64 big-endian bytes (top 16 zero); G2
coordinates are `c0 || c1`; scalars are 32 big-endian bytes, not reduced mod r;
the point at infinity is all zeros.

## zkcrypto/

`g1_uncompressed_valid_test_vectors.dat` and `g2_uncompressed_valid_test_vectors.dat`:
`k*G` for `k = 0..999`, from [zkcrypto/bls12_381](https://github.com/zkcrypto/bls12_381)
and reused verbatim by arkworks `ark-bls12-381` (copied from ark-bls12-381 0.5.0,
`src/curves/tests/`). License: MIT or Apache-2.0.

Encoding: big-endian, 48 bytes per base field element, G2 coordinates `c1 || c0`;
the top three bits of the first byte are flags (`0x40` = point at infinity).
