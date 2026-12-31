// 32-бітний unsigned, побітові операції, зсуви й явні перетворення.
int main() {
    unsigned value = 0x80u;
    if ((value & 0x7fu) != 0u) return 1;

    value |= 3u;
    if (value != 131u) return 2;
    value >>= 1;
    if (value != 65u) return 3;
    value <<= 1;
    if (value != 130u) return 4;
    value ^= 0xffu;
    if (value != 125u) return 5;
    value &= 0x7fu;
    if (value != 125u) return 6;

    unsigned quotient = 130u / 2u;
    unsigned remainder = 131u % 10u;
    if (quotient != 65u || remainder != 1u) return 7;

    unsigned shifted = 1u << 7;
    if (shifted != 128u || (shifted >> 2) != 32u) return 8;

    int signed_value = -128;
    if ((signed_value >> 1) != -64) return 9;
    if (((0x52 & 0x0f) != 2) || ((0x52 | 0x0f) != 95) ||
        ((0x52 ^ 0x0f) != 93) || ((~0) != -1)) return 10;

    unsigned from_negative = static_cast<unsigned>(-1);
    if (!(from_negative > 0u)) return 11;
    char narrow = static_cast<char>(0x180u);
    if (narrow != -128) return 12;

    return 0;
}
