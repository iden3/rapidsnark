#ifndef KECCAK256_HPP
#define KECCAK256_HPP

#include <cstddef>
#include <cstdint>

// Keccak-256 as Ethereum and snarkjs use it: the original Keccak padding, not
// the one of SHA3-256.
void keccak256(const uint8_t *data, size_t size, uint8_t hash[32]);

#endif // KECCAK256_HPP
