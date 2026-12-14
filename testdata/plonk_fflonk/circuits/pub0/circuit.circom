pragma circom 2.1.0;

// No public signals. PLONK and FFLONK still need the first Lagrange
// polynomial for such a circuit.
template NoPublic(n) {
    signal input a;
    signal input b;

    signal acc[n];

    acc[0] <== a * a + b;
    for (var i = 1; i < n; i++) {
        acc[i] <== acc[i-1] * acc[i-1] + b + 1;
    }
}

component main = NoPublic(6);
