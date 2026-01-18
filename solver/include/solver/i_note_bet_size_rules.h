#pragma once

#include <vector>

class RoundView;

class IBetActionMapper {
public:
    virtual ~IBetActionMapper() = default;

    virtual int getBetSize(int action_id, const RoundView& round_state) const = 0;
    virtual std::vector<int> getLegalActions(const RoundView& round_state) const = 0;
};
