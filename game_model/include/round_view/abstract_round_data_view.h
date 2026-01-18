#pragma once

#include "round_view/round_data.h"


class AbstractRoundDataView {
public:
    explicit AbstractRoundDataView(RoundData& round_data) 
        : round_data_(&round_data) {}
    
    void bind(RoundData& round_data) {
        round_data_ = &round_data;
    }

protected:
    const RoundData& data_ref() const { return *round_data_; }
    RoundData& data_ref() { return *round_data_; }

private:
    RoundData* round_data_;
};

