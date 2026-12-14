# BLS12-381 prover test circuits

Groth16 test circuits from snarkjs, gnark and arkworks, ported to circom where
needed and compiled with `circom -p bls12381`. `tools/test_bls12381.sh` proves
each with rapidsnark and verifies with both snarkjs and rapidsnark;
`tools/gen_bls12381_testdata.sh` regenerates the keys and witnesses (throwaway
trusted setup, test use only). The files here were made with snarkjs 0.8.0 and
circom 2.2.3.

| Directory | Origin | What the origin project checks |
|---|---|---|
| `snarkjs_multiplier` | snarkjs `test/groth16/circuit.circom` with its `input.json`, unchanged | prove and verify |
| `cubic` | gnark v0.15.0 `examples/cubic` | x=3, y=35 proves; x=42, y=42 must fail |
| `repeated_squaring` | gnark v0.15.0 `internal/backend/circuits/reference_small.go` | x=2, y=2^32 proves; x=3, y=2^32 must fail |
| `repeated_mul` | ark-groth16 0.5.0 `MySillyCircuit` (`src/test.rs`) | proof for random a, b verifies against [c] and not against [a] |

gnark runs its examples and test circuits on BLS12-381 among other curves.
arkworks runs `MySillyCircuit` on BN254, BLS12-377 and BW6-761; the BLS12-381
version here uses fixed pseudo-random a and b (SHA-256 of a label, mod r).

## Files

- `input.json`, `witness.wtns`: a satisfying witness
- `proof.json`, `public.json`: snarkjs's proof of that witness, which ctest
  verifies with rapidsnark's verifier (`bls12_381_verify_*`)
- `repeated_mul/proof_not_in_subgroup.json`: `proof.json` with a point of order
  3 added to `pi_a`. It still passes the pairing check, so only the verifier's
  subgroup check rejects it.
- `repeated_mul/proof_aliased.json`: `proof.json` with q added to a coordinate
  of `pi_a`. It is the same point written another way, which the verifier must
  reject as snarkjs 0.8.0 does.
- `repeated_mul/proof_not_affine.json`: `proof.json` with 2 as the third
  coordinate of `pi_a`, where a proof point has 1.
- `repeated_mul/public_not_reduced.json`: `public.json` with r added to the
  signal, which the verifier must reject as snarkjs does.
- `repeated_mul/public_not_decimal.json`: `public.json` with a space before the
  signal. The verifier must refuse it as invalid input, not read it as a number.
  All five come from `tools/bls12381_invalid_proof.js`.
- `bad_input.json`, `bad_public.json`, `bad_witness.wtns`: gnark's failing
  inputs. circom refuses to compute a witness that breaks a constraint, so
  `bad_witness.wtns` is the witness of the valid `bad_input.json` with its
  public signals replaced by `bad_public.json` (`tools/wtns_patch.js`). It
  satisfies every constraint except the ones that tie the public signal to the
  rest, which is what gnark's solver reports for those inputs. rapidsnark does
  not check witnesses, so the test expects the resulting proof to be rejected.
- `wrong_public.json`: public signals the proof must not verify against
  (arkworks' `[a]` instead of `[c]`)
- `circom.flags`: extra circom flags (`--O0` keeps all six identical
  `repeated_mul` constraints)
