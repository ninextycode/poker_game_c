#include "solver/binary_utils/binary_utils.h"
#include "hand_data/stage.h"

#include <limits>
#include <stdexcept>

void BinaryUtils::writeU64(ofstream& out, uint64_t v) {
    out.write(reinterpret_cast<const char*>(&v), sizeof(v));
}

uint64_t BinaryUtils::readU64(ifstream& in) {
    uint64_t v = 0;
    in.read(reinterpret_cast<char*>(&v), sizeof(v));
    if (!in) {
        throw runtime_error("BinaryUtils::readU64: failed to read from stream");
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
