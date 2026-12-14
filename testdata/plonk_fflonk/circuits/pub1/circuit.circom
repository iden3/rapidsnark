pragma circom 2.1.0;

// One public signal (the output) and no constant terms, so the commitment of
// the constants polynomial (Qc) in the zkey is the point at infinity.
template OnePublic(n) {
    signal input a;
    signal input b;
    signal output c;

    signal acc[n];

    acc[0] <== a * a + b;
    for (var i = 1; i < n; i++) {
        acc[i] <== acc[i-1] * acc[i-1] + b;
    }

    c <== acc[n-1];
}

component main = OnePublic(8);
