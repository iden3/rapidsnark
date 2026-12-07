pragma circom 2.0.0;

// Test circuit for the BLS12-381 prover. The squaring chain makes the
// witness values look random, so the MSMs see full-width scalars.
template SquareChain(n) {
    signal input a;   // public
    signal input b;   // public
    signal input k;   // private
    signal output out;

    signal x[n];
    x[0] <== a * k;
    for (var i = 1; i < n; i++) {
        x[i] <== x[i-1] * x[i-1] + b;
    }
    out <== x[n-1] * k;
}

component main {public [a, b]} = SquareChain(600);
