pragma circom 2.0.0;

// snarkjs's Groth16 test circuit (snarkjs test/groth16/circuit.circom),
// unchanged apart from the pragma, with its input {"a": 11, "b": 2}.

template Multiplier(n) {
    signal input a;
    signal input b;
    signal output c;

    signal int[n];

    int[0] <== a*a + b;
    for (var i=1; i<n; i++) {
	int[i] <== int[i-1]*int[i-1] + b;
    }

    c <== int[n-1];
}

component main  {public [a]} = Multiplier(1000);
