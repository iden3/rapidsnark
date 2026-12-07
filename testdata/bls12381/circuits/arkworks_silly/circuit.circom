pragma circom 2.0.0;

// arkworks ark-groth16 MySillyCircuit (src/test.rs, ark-groth16 0.5.0):
// a * b = c enforced six times, with c the only public input. arkworks proves
// it for random a, b and checks that verifying against [a] instead of [c]
// fails (wrong_public.json). Compiled with --O0 so all six constraints stay.

template MySillyCircuit() {
    signal input a;
    signal input b;
    signal input c;

    for (var i = 0; i < 6; i++) {
        a * b === c;
    }
}

component main {public [c]} = MySillyCircuit();
