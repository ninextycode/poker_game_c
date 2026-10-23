#include <gtest/gtest.h>

#include "solver/round_cards/hand_range.h"

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

using namespace std;
namespace fs = filesystem;

TEST(HandRangeSerialize, RoundTripPreservesAll1326Weights) {
    HandRange original;
    for (size_t i = 0; i < 1326; ++i) {
        const Hand h = Hand::from1326Index(i);
        original.setWeight(h[0], h[1], 1e-6 * static_cast<double>(i + 1));
    }

    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path path = fs::temp_directory_path() / ("hand_range_bin_" + to_string(stamp) + ".bin");

    ASSERT_NO_THROW(original.serialize(path));
    HandRange loaded;
    ASSERT_NO_THROW(loaded = HandRange::deserialize(path));

    for (size_t i = 0; i < 1326; ++i) {
        EXPECT_DOUBLE_EQ(original.getWeightByIndex(i), loaded.getWeightByIndex(i)) << "i=" << i;
    }

    fs::remove(path);
}

// a uniform range is written as its 8-byte magic only and must read back as uniform
TEST(HandRangeSerialize, RoundTripUniformRange) {
    HandRange original = HandRange::createUnifromRange();
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path path = fs::temp_directory_path() / ("hand_range_uniform_" + to_string(stamp) + ".bin");
    original.serialize(path);
    EXPECT_EQ(fs::file_size(path), 8u);
    const HandRange loaded = HandRange::deserialize(path);
    EXPECT_TRUE(loaded.isUniform());
    for (size_t i = 0; i < 1326; ++i) {
        EXPECT_DOUBLE_EQ(1.0, loaded.getWeightByIndex(i)) << "i=" << i;
    }
    fs::remove(path);
}

TEST(HandRangeSerialize, DeserializeBadMagicWithCorrectFileSizeThrows) {
    constexpr size_t k_bytes = 8 + 1326 * sizeof(double);
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path path = fs::temp_directory_path() / ("hand_range_badmagic_" + to_string(stamp) + ".bin");
    {
        vector<char> buf(k_bytes, '\0');
        memcpy(buf.data(), "BADMAGIC", 8);
        ofstream out(path, ios::binary);
        out.write(buf.data(), static_cast<streamsize>(buf.size()));
    }
    EXPECT_THROW(static_cast<void>(HandRange::deserialize(path)), runtime_error);
    fs::remove(path);
}

TEST(HandRangeSerialize, DeserializeWrongFileSizeThrows) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path path = fs::temp_directory_path() / ("hand_range_short_" + to_string(stamp) + ".bin");
    {
        ofstream out(path, ios::binary);
        out.put('x');
    }
    EXPECT_THROW(static_cast<void>(HandRange::deserialize(path)), runtime_error);
    fs::remove(path);
}
