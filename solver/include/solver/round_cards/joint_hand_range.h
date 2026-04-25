#pragma once

#include "hand_data/hand.h"
#include "solver/round_cards/hand_range.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

using namespace std;

class JointHandRange {
public:
    JointHandRange(const vector<HandRange>& ranges);
    ~JointHandRange() = default;

    double getProbability(const vector<Hand>& hands) const;

private:
    // eigen data
};