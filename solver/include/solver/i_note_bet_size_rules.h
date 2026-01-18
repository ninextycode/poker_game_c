#pragma once

#include <vector>
#include <memory>

using namespace std;


class RoundView;

class IBetActionMapper {
public:
    virtual ~IBetActionMapper() = default;

    virtual int getBetSize(int action_id, const RoundView& round_state) const = 0;
    virtual vector<int> getLegalActions(const RoundView& round_state) const = 0;
};


class CheckDuplicateActions {
public:
    static bool noDuplicateActions(
        double starting_stack, int n_players,
        shared_ptr<IBetActionMapper> bet_size_rules
    );
};