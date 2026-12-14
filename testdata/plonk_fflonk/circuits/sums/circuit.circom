pragma circom 2.1.0;

// Products of sums. Each constraint multiplies two linear combinations of
// several signals, which the PLONK and FFLONK setups turn into addition gates.
// Large enough for the prover's loops to be split among threads.
template Sums(n) {
    signal input x[3];
    signal input y;
    signal output out;

    signal acc[n+1];

    acc[0] <== x[0] * x[1] + x[2];
    for (var i = 0; i < n; i++) {
        acc[i+1] <== (acc[i] + x[i % 3] + 2 * y) * (acc[i] - x[(i + 1) % 3] + i + 1);
    }

    out <== acc[n];
}

component main {public [y]} = Sums(12);
