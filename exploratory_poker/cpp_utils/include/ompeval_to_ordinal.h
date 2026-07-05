#pragma once

#include <cstdint>
#include <array>


using namespace std;

class OmpevToOrdMapper {
public:
    static uint16_t getOrdValue(uint16_t ompev_val) {
        return ompeval_to_ord_map[ompev_val - 4143];
    }
private:
    static const array<uint16_t, 32732> ompeval_to_ord_map;
};

