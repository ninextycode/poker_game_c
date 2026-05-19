#include "solver/serialization/binary_utils.h"
#include "hand_data/stage.h"

#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

uint64_t BinaryUtils::readU64(istream& in) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        char c{};
        if (!in.get(c)) {
            throw runtime_error("BinaryUtils::readU64: short read");
        }
        v |= static_cast<uint64_t>(static_cast<unsigned char>(c)) << (8 * i);
    }
    return v;
}

void BinaryUtils::writeU64(ostream& out, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        out.put(static_cast<char>((v >> (8 * i)) & 0xff));
    }
}

uint32_t BinaryUtils::readU32(istream& in) {
    uint32_t u = 0;
    for (int i = 0; i < 4; ++i) {
        char c{};
        if (!in.get(c)) {
            throw runtime_error("BinaryUtils::readU32: short read");
        }
        u |= static_cast<uint32_t>(static_cast<unsigned char>(c)) << (8 * i);
    }
    return u;
}

void BinaryUtils::writeU32(ostream& out, uint32_t u) {
    for (int i = 0; i < 4; ++i) {
        out.put(static_cast<char>((u >> (8 * i)) & 0xff));
    }
}

float BinaryUtils::readF32(istream& in) {
    const uint32_t u = readU32(in);
    float f{};
    static_assert(sizeof(f) == sizeof(u));
    memcpy(&f, &u, sizeof(f));
    return f;
}

void BinaryUtils::writeF32(ostream& out, float v) {
    uint32_t u = 0;
    static_assert(sizeof(float) == sizeof(uint32_t));
    memcpy(&u, &v, sizeof(v));
    writeU32(out, u);
}

bool BinaryUtils::readCheckMagic8(istream& in, array<char, 8> const& expected) {
    array<char, 8> magic{};
    in.read(magic.data(), static_cast<streamsize>(magic.size()));
    return magic == expected;
}

void BinaryUtils::readExpectMagic8(istream& in, array<char, 8> const& expected, string_view context) {
    if (!readCheckMagic8(in, expected)) {
        throw runtime_error(string(context));
    }
}

void BinaryUtils::writeMagic8(ostream& out, array<char, 8> const& magic) {
    out.write(magic.data(), static_cast<streamsize>(magic.size()));
}

void BinaryUtils::ensureNoTrailingData(istream& in, string_view context) {
    if (!in || in.peek() != EOF) {
        throw runtime_error(string(context));
    }
}

uint64_t BinaryUtils::uintFromBytes(uint8_t const* p, size_t n) noexcept {
    uint64_t v = 0;
    for (size_t i = 0; i < n && i < 8; ++i) {
        v |= static_cast<uint64_t>(p[i]) << (8 * i);
    }
    return v;
}

void BinaryUtils::writeBlob(ofstream& out, const vector<byte>& buf) {
    if (buf.size() > static_cast<size_t>(numeric_limits<uint32_t>::max())) {
        throw length_error("BinaryUtils::writeBlob: buffer exceeds uint32_t length");
    }
    const uint32_t sz = static_cast<uint32_t>(buf.size());
    out.write(reinterpret_cast<const char*>(&sz), sizeof(sz));
    out.write(reinterpret_cast<const char*>(buf.data()), static_cast<streamsize>(buf.size()));
}

vector<byte> BinaryUtils::readBlob(ifstream& in) {
    uint32_t sz = 0;
    in.read(reinterpret_cast<char*>(&sz), sizeof(sz));
    if (!in) {
        throw runtime_error("BinaryUtils::readBlob: failed to read size from stream");
    }
    vector<byte> buf(sz);
    if (sz > 0) {
        in.read(reinterpret_cast<char*>(buf.data()), static_cast<streamsize>(sz));
        if (!in) {
            throw runtime_error("BinaryUtils::readBlob: failed to read payload from stream");
        }
    }
    return buf;
}

void BinaryUtils::appendRoundActions(vector<byte>& buf, const RoundActions& actions) {
    for (int street = PREFLOP; street <= RIVER; street++) {
        appendVec<int>(buf, actions[street]);
    }
}

RoundActions BinaryUtils::readRoundActions(const vector<byte>& buf, size_t& idx) {
    RoundActions actions;
    for (int street = PREFLOP; street <= RIVER; street++) {
        actions[street] = readVec<int>(buf, idx);
    }
    return actions;
}
