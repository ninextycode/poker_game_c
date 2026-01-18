#pragma once

#include "round_view/round_data.h"
class StreetView {
public:
    explicit StreetView(RoundData& round_data);

private:
    RoundData* round_data_;
};
