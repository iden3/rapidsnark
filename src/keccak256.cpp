#include "keccak256.hpp"

namespace {

const uint64_t roundConstants[24] = {
    0x0000000000000001ULL, 0x0000000000008082ULL, 0x800000000000808aULL, 0x8000000080008000ULL,
    0x000000000000808bULL, 0x0000000080000001ULL, 0x8000000080008081ULL, 0x8000000000008009ULL,
    0x000000000000008aULL, 0x0000000000000088ULL, 0x0000000080008009ULL, 0x000000008000000aULL,
    0x000000008000808bULL, 0x800000000000008bULL, 0x8000000000008089ULL, 0x8000000000008003ULL,
    0x8000000000008002ULL, 0x8000000000000080ULL, 0x000000000000800aULL, 0x800000008000000aULL,
    0x8000000080008081ULL, 0x8000000000008080ULL, 0x0000000080000001ULL, 0x8000000080008008ULL
};

const int rotations[24] = {
    1, 3, 6, 10, 15, 21, 28, 36, 45, 55, 2, 14, 27, 41, 56, 8, 25, 43, 62, 18, 39, 61, 20, 44
};

const int laneOrder[24] = {
    10, 7, 11, 17, 18, 3, 5, 16, 8, 21, 24, 4, 15, 23, 19, 13, 12, 2, 20, 14, 22, 9, 6, 1
};

// 1088 bits: the rate of Keccak-256.
const size_t rate = 136;

inline uint64_t rotateLeft(uint64_t x, int n) {
    return (x << n) | (x >> (64 - n));
}

void permute(uint64_t state[25]) {
    for (int round = 0; round < 24; round++) {
        uint64_t c[5];

        for (int x = 0; x < 5; x++) {
            c[x] = state[x] ^ state[x + 5] ^ state[x + 10] ^ state[x + 15] ^ state[x + 20];
        }
        for (int x = 0; x < 5; x++) {
            const uint64_t d = c[(x + 4) % 5] ^ rotateLeft(c[(x + 1) % 5], 1);
            for (int y = 0; y < 25; y += 5) {
                state[y + x] ^= d;
            }
        }

        uint64_t lane = state[1];
        for (int i = 0; i < 24; i++) {
            const int j = laneOrder[i];
            const uint64_t next = state[j];
            state[j] = rotateLeft(lane, rotations[i]);
            lane = next;
        }

        for (int y = 0; y < 25; y += 5) {
            for (int x = 0; x < 5; x++) {
                c[x] = state[y + x];
            }
            for (int x = 0; x < 5; x++) {
                state[y + x] ^= (~c[(x + 1) % 5]) & c[(x + 2) % 5];
            }
        }

        state[0] ^= roundConstants[round];
    }
}

inline void absorbByte(uint64_t state[25], size_t pos, uint8_t byte) {
    state[pos / 8] ^= (uint64_t)byte << (8 * (pos % 8));
}

} // namespace

void keccak256(const uint8_t *data, size_t size, uint8_t hash[32]) {
    uint64_t state[25] = { 0 };
    size_t pos = 0;

    for (size_t i = 0; i < size; i++) {
        absorbByte(state, pos, data[i]);
        if (++pos == rate) {
            permute(state);
            pos = 0;
        }
    }

    absorbByte(state, pos, 0x01);
    absorbByte(state, rate - 1, 0x80);
    permute(state);

    for (size_t i = 0; i < 32; i++) {
        hash[i] = (uint8_t)(state[i / 8] >> (8 * (i % 8)));
    }
}
