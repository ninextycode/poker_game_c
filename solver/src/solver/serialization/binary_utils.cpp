#include "solver/serialization/binary_utils.h"
#include "hand_data/stage.h"

#include <limits>
#include <stdexcept>
#include <string>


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

void BinaryUtils::writeBlob(ostream& out, const vector<byte>& buf) {
    if (buf.size() > static_cast<size_t>(numeric_limits<uint32_t>::max())) {
        throw length_error("BinaryUtils::writeBlob: buffer exceeds uint32_t length");
    }
    write(out, static_cast<uint32_t>(buf.size()));
    out.write(reinterpret_cast<const char*>(buf.data()), static_cast<streamsize>(buf.size()));
}

vector<byte> BinaryUtils::readBlob(istream& in) {
    const uint32_t sz = read<uint32_t>(in);
    vector<byte> buf(sz);
    if (sz > 0) {
        in.read(reinterpret_cast<char*>(buf.data()), static_cast<streamsize>(sz));
        if (!in) {
            throw runtime_error("BinaryUtils::readBlob: failed to read payload from stream");
        }
    }
    return buf;
}

void BinaryUtils::writeRoundActions(vector<byte>& buf, const RoundActions& actions) {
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

void BinaryUtils::writeRoundActions(ostream& out, const RoundActions& actions) {
    // same wire format as the byte-buffer overload
    vector<byte> out_vec;
    writeRoundActions(out_vec, actions);
    out.write(reinterpret_cast<const char*>(out_vec.data()), static_cast<streamsize>(out_vec.size()));
}

RoundActions BinaryUtils::readRoundActions(istream& in) {
    RoundActions actions;
    for (int street = PREFLOP; street <= RIVER; street++) {
        actions[street] = readVec<int>(in);
    }
    return actions;
}
