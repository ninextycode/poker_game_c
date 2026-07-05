#pragma once 
#include <cstdint>
#include <vector>
#include <string>

using namespace std;

namespace utils {
    struct CombinationDist {
        vector<uint16_t> ids;    // combination ids in [0,7461]
        vector<uint32_t> counts; // counts per id
        bool dropped_zeroes = false;

        CombinationDist(int preallocate=7462);
        void removeZeros();

        vector<char> getBinaryData();
        vector<char> getBinaryDataUInt16();

        void toBinaryFile(const string& path, bool count_as_uint16 = false);
        void toJsonFile(const string& path);

        static CombinationDist fromBinaryFile(const string& path);
    };

    void writeCombinationDistVectorToBinaryFile(
        const string& path,
        vector<CombinationDist>& dists,
        vector<vector<uint8_t>> card_tags,
        bool count_as_uint16 = false
    );
}
