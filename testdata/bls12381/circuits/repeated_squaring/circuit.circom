pragma circom 2.0.0;

// gnark internal/backend/circuits/reference_small.go (gnark v0.15.0): x is
// squared 5 times and must equal the public y. gnark runs it on every curve,
// BLS12-381 included, with good x = 2, y = 2^32 and bad x = 3, y = 2^32
// (bad_input.json / bad_public.json).

template RepeatedSquaring(n) {
    signal input x;
    signal input y;

    signal sq[n];
    sq[0] <== x * x;
    for (var i = 1; i < n; i++) {
        sq[i] <== sq[i-1] * sq[i-1];
    }

    y === sq[n-1];
}

component main {public [y]} = RepeatedSquaring(5);
