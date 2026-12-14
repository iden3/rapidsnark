pragma circom 2.1.0;

// Four public signals (the output and three public inputs) and constant terms.
template FourPublic(n) {
    signal input a;
    signal input b;
    signal input c;
    signal output d;

    signal acc[n];

    acc[0] <== a * a + b * 2 + c + 3;
    for (var i = 1; i < n; i++) {
        acc[i] <== acc[i-1] * acc[i-1] + b + 4;
    }

    d <== acc[n-1];
}

component main {public [a, b, c]} = FourPublic(10);
