# PLONK and FFLONK prover fixtures

Small circuits for testing the PLONK and FFLONK provers on both curves.

| Circuit | Public signals | Why it is here |
|---|---|---|
| `pub0` | 0 | No public signals: the provers still need the first Lagrange polynomial |
| `pub1` | 1 | No constant terms: the commitment `Qc` in the key is the point at infinity |
| `pub4` | 4 | Public inputs and an output, with constant terms |
| `sums` | 2 | Products of sums, which the setup turns into addition gates |

`circuits/<circuit>` holds the circom source and the input. `<curve>/<circuit>`
holds, for `bn254` and `bls12381`:

- `witness.wtns`: the witness of the input.
- `bad_witness.wtns`: the same with its last signal changed. It does not
  satisfy the circuit, and the provers must refuse it.
- `<protocol>.zkey` and `<protocol>_vkey.json`: the proving and verification keys.
- `<protocol>_vectors.json`: proofs made by snarkjs with known blinding values.
  Given the same values, rapidsnark must produce the same proof. Each case
  holds the blinding values, the challenges, the proof and the public signals.
  The blinding sets are `seeded` (fixed pseudo-random values), `zero` and `max`
  (every value is r - 1).

Everything except the sources is made by `tools/gen_plonk_fflonk_testdata.sh`,
here with snarkjs 0.8.0 and circom 2.2.3. The powers of tau behind the keys are
a throwaway ceremony made by that script: never use these keys for anything but
tests.
