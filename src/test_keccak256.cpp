// Keccak-256 against known answers: the empty string and "abc" (the values
// Ethereum documents), and messages around the 136-byte block size, whose
// hashes were computed with @noble/hashes, the library snarkjs uses.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "keccak256.hpp"

static std::string toHex(const uint8_t *data, size_t size) {
    static const char digits[] = "0123456789abcdef";
    std::string hex;
    for (size_t i = 0; i < size; i++) {
        hex += digits[data[i] >> 4];
        hex += digits[data[i] & 15];
    }
    return hex;
}

int main() {
    struct Case { size_t size; const char *hash; };

    // Message of the given size, byte i being (7 i + 3) mod 251.
    const Case cases[] = {
        { 0,    "c5d2460186f7233c927e7db2dcc703c0e500b653ca82273b7bfad8045d85a470" },
        { 1,    "69c322e3248a5dfc29d73c5b0553b0185a35cd5bb6386747517ef7e53b15e287" },
        { 3,    "7d228cdb40e661b0731cd20c876de675137701233a19b450a36e53a053407a22" },
        { 135,  "950cc2f7fd67c6843885709b0d05d5e7366c4e636d94aa9b86e539a524082abc" },
        { 136,  "c499dc7b32f746a6845515da58245f4b13d986609446d9bb9aaa54e8e3a2cdef" },
        { 137,  "055c1843141aad95d0fe2008549ca604929503d5aaf649c34007d13a2bf641ef" },
        { 272,  "d46935b4b6cfb4cac807698e418d4e82d2c7271f5c9ca1e13f093a7c7c5df819" },
        { 1000, "a33f557ec5eb06904f1a2ab55c67ac7049911c0cd2deac5b415ddd61a388189d" },
    };

    int failed = 0;
    uint8_t hash[32];

    for (const Case &c : cases) {
        std::vector<uint8_t> message(c.size);
        for (size_t i = 0; i < c.size; i++) {
            message[i] = (uint8_t)((i * 7 + 3) % 251);
        }
        keccak256(message.data(), message.size(), hash);
        if (toHex(hash, 32) != c.hash) {
            printf("FAIL - %zu bytes: got %s, expected %s\n", c.size, toHex(hash, 32).c_str(), c.hash);
            failed++;
        }
    }

    const char *abc = "abc";
    const char *abcHash = "4e03657aea45a94fc7d47ba826c8d667c0d1e6e33a64a036ec44f58fa12d6c45";
    keccak256((const uint8_t *)abc, strlen(abc), hash);
    if (toHex(hash, 32) != abcHash) {
        printf("FAIL - \"abc\": got %s, expected %s\n", toHex(hash, 32).c_str(), abcHash);
        failed++;
    }

    printf("keccak256: %d known answers, %d failed\n", (int)(sizeof(cases) / sizeof(cases[0])) + 1, failed);
    return failed == 0 ? 0 : 1;
}
