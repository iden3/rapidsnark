pragma circom 2.0.0;

// gnark examples/cubic (gnark v0.15.0): x^3 + x + 5 == y, with y public.
// gnark's TestCubicEquation proves x = 3, y = 35 on every curve, BLS12-381
// included, and expects x = 42, y = 42 to fail (bad_input.json / bad_public.json).

template Cubic() {
    signal input x;
    signal input y;

    signal x2;
    signal x3;
    x2 <== x * x;
    x3 <== x2 * x;

    y === x3 + x + 5;
}

component main {public [y]} = Cubic();
