## Important note 

**This is a new implementation of rapidsnark. The original (and now obsoleted) implementation is available here: [rapidsnark-old](https://github.com/iden3/rapidsnark-old).**

# rapidsnark

Rapidsnark is a fast zkSnark proof generator written in C++ and Intel/ARM assembly. It generates proofs for circuits created with [circom](https://github.com/iden3/circom) and [snarkjs](https://github.com/iden3/snarkjs).

Supported proof systems: Groth16, PLONK and FFLONK. The prover picks the proof system from the zkey, so the command is the same for the three. The `verifier` binary and `groth16_verify` verify Groth16 proofs only; verify PLONK and FFLONK proofs with snarkjs.

Supported curves: BN254 (`bn128` in snarkjs) and BLS12-381 (`bls12381`, circom `-p bls12381`). The prover picks the curve from the zkey; a build can leave either curve out (see [Leaving a curve out of the build](#leaving-a-curve-out-of-the-build)). The `verifier` binary and `groth16_verify` verify both, picking the curve from the verification key. Every proof system is tested on both curves against snarkjs 0.8.0.

## Dependencies

Install gcc, cmake, libsodium, and gmp (development libraries).

On Ubuntu:

```
sudo apt-get install build-essential cmake libgmp-dev libsodium-dev nasm curl m4
```

On MacOS:

```
brew install cmake gmp libsodium nasm
```

## Compile prover in standalone mode

### Compile prover for x86_64 host machine

```sh
git submodule update --init --recursive
./build_gmp.sh host
make host
```

### Compile prover for macOS arm64 host machine

```sh
git submodule update --init --recursive
./build_gmp.sh macos_arm64
make macos_arm64
```

### Compile prover for linux arm64 machine

```sh
git submodule update --init --recursive
./build_gmp.sh aarch64
make host_arm64
```

### Compile prover for Android

Install Android NDK from https://developer.android.com/ndk or using the SDK Manager in Android Studio.

Set the value of ANDROID_NDK environment variable to the absolute path of Android NDK root directory.

Examples:

```sh
export ANDROID_NDK=/home/test/Android/Sdk/ndk/23.1.7779620  # NDK is installed by "SDK Manager" in Android Studio.
export ANDROID_NDK=/home/test/android-ndk-r23b              # NDK is installed as a stand-alone package.
```

Prerequisites for building on Ubuntu:

```sh
apt-get install curl xz-utils build-essential cmake m4 nasm
```

Compilation:

```sh
git submodule update --init --recursive
./build_gmp.sh android
make android
```

### Compile prover for iOS

Install Xcode.

```sh
git submodule update --init --recursive
./build_gmp.sh ios
make ios
```

Open the generated Xcode project and compile the prover.

## Build for iOS emulator

Install Xcode.

```sh
git submodule update --init --recursive
./build_gmp.sh ios_simulator
make ios_simulator
```

Files that you need to copy to your XCode project to link against Rapidsnark:
* build_prover_ios_simulator/src/Debug-iphonesimulator/librapidsnark.a
* build_prover_ios_simulator/src/Debug-iphonesimulator/libfq.a (BN254)
* build_prover_ios_simulator/src/Debug-iphonesimulator/libfr.a (BN254)
* build_prover_ios_simulator/src/Debug-iphonesimulator/libbls12381fq.a (BLS12-381)
* build_prover_ios_simulator/src/Debug-iphonesimulator/libbls12381fr.a (BLS12-381)
* depends/gmp/package_iphone_simulator/lib/libgmp.a

## Leaving a curve out of the build

Both curves are built by default. A build that needs only one, such as a
mobile app, can leave the other out with the CMake options `USE_BN254=OFF` or
`USE_BLS12_381=OFF`. The Makefile targets take them in `EXTRA_CMAKE_ARGS`:

```sh
make android EXTRA_CMAKE_ARGS=-DUSE_BLS12_381=OFF   # BN254 only
make ios EXTRA_CMAKE_ARGS=-DUSE_BN254=OFF           # BLS12-381 only
```

The build then has no code or field libraries for that curve (`libfq`/`libfr`
for BN254, `libbls12381fq`/`libbls12381fr` for BLS12-381), and the prover and
verifier refuse its zkeys and verification keys with an error that names the
option. On x86_64 Linux, leaving BLS12-381 out makes the stripped
`librapidsnark.so` 35% smaller and `prover` 39% smaller.

## Building proof

After compilation, the prover is available in the build directory.

You can replace the snarkjs commands:

```sh
snarkjs groth16 prove <circuit.zkey> <witness.wtns> <proof.json> <public.json>
snarkjs plonk prove <circuit.zkey> <witness.wtns> <proof.json> <public.json>
snarkjs fflonk prove <circuit.zkey> <witness.wtns> <proof.json> <public.json>
```

with:

```sh
./package/bin/prover <circuit.zkey> <witness.wtns> <proof.json> <public.json>
```

The prover reads the proof system and the curve from the zkey: a zkey made by
`snarkjs groth16 setup` gives a Groth16 proof, one made by
`snarkjs plonk setup` a PLONK proof, and one made by `snarkjs fflonk setup` an
FFLONK proof. The proof and the public signals are written as snarkjs writes
them.

With PLONK and FFLONK, a witness that does not satisfy the circuit is an error,
and no proof is written. With Groth16 the prover writes a proof that does not
verify.

### Using the library

`prover.h` has two sets of functions:

* `rapidsnark_prove`, `rapidsnark_prover_create`, `rapidsnark_prover_prove`
  and the rest of the `rapidsnark_*` functions take a zkey of any of the proof
  systems. The size of the proof buffer depends on the proof system and the
  curve: get it from `rapidsnark_proof_size_for_zkey_buf`.
* The `groth16_*` functions take Groth16 zkeys only, as before, and refuse any
  other.

## Verifying proof

The verifier is for Groth16 proofs. Verify a PLONK proof with
`snarkjs plonk verify <verification_key.json> <public.json> <proof.json>`, and
an FFLONK proof with `snarkjs fflonk verify` and the same arguments.

You can replace the snarkjs command:

```sh
snarkjs groth16 verify <verification_key.json> <public.json> <proof.json>
```

with:

```sh
./package/bin/verifier <verification_key.json> <public.json> <proof.json>
```

Like snarkjs 0.8.0, the verifier accepts one way of writing a proof, so that a
valid proof cannot be rewritten into another valid one. It reports an invalid
proof when:

* a point of the proof is not written `[x, y, 1]` with coordinates below the
  field modulus (`[0, 1, 0]` is the point at infinity);
* a point of the proof is off the curve or outside the prime-order subgroup;
* a public signal is not below the order of the scalar field.

Numbers are read as decimal strings only. Any other text, such as a number in
hexadecimal or with white space around it, is an error, not a number.

## Compile prover in server mode

```sh
npm install
git submodule update --init --recursive
npx task buildPistache
npx task buildProverServer
```

## Launch prover in server mode
```sh
./build/proverServer  <port> <circuit1_zkey> <circuit2_zkey> ... <circuitN_zkey>
```

For each circuit, compile it with `circom --c` to generate the C++ witness generator. Copy the compiled executable to the `build` folder so the server can generate witnesses and proofs.

See `/tools/request.js` for an example of calling the server endpoints with Node.js.

To test a request, pass an `input.json` as a parameter:
```sh
node tools/request.js <input.json> <circuit>
```

## Wrappers

Rapidsnark can be used with several programming languages and environments through wrappers that provide integration with the original library. Below is a list of available wrappers:

| Wrapper      | Repository Link                         |
| ------------ |-----------------------------------------|
| Go           | https://github.com/iden3/go-rapidsnark  |
| iOS          | https://github.com/iden3/ios-rapidsnark |
| Android      | https://github.com/iden3/android-rapidsnark |
| React Native | https://github.com/iden3/react-native-rapidsnark |
| Flutter      | https://github.com/iden3/flutter-rapidsnark |

## Benchmark

The prover parallelizes proof generation as much as possible.

The prover is much faster than snarkjs and faster than bellman.

[TODO] Some comparative tests should be done.

## Run tests

You need to perform all the steps from the
[Compile prover in standalone mode](#compile-prover-in-standalone-mode) section.
After that you can run tests with the following command from the build
directory:

```sh
# Make sure you are in the build directory
# ./build_prover for linux, ./build_prover_macos_arm64 for macOS.
cmake --build . --parallel && ctest --rerun-failed --output-on-failure
```

To run just the `test_public_size` test for custom zkey to measure the
performance, you can run the following command from the build directory:

```sh
src/test_public_size ../testdata/circuit_final.zkey 86
```

`tools/test_bls12381.sh` proves the BLS12-381 test circuits and the BN254 one,
and checks every proof with both snarkjs and the `verifier` binary, which must
agree. It needs Node.js and snarkjs 0.8.0 or later:

```sh
./tools/test_bls12381.sh package/bin/prover "npx -y snarkjs@0.8.0"
```

`tools/test_plonk_fflonk.sh` does the same for PLONK and FFLONK on both
curves, with snarkjs as the verifier:

```sh
./tools/test_plonk_fflonk.sh package/bin/prover "npx -y snarkjs@0.8.0"
```

The PLONK and FFLONK provers are also compared with snarkjs without running
it: `ctest` gives each prover the blinding values of proofs that snarkjs made,
and requires the same proofs (see `testdata/plonk_fflonk/README.md`).

## Other

This project is tested with BrowserStack

## License

rapidsnark is part of the iden3 project copyright 2021 0KIMS association and published with LGPL-3 license. Please check the COPYING file for more details.
