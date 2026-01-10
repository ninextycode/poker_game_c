#pragma once

#include "game_model/round_view/round_data.h"
class StreetView {
public:
    explicit StreetView(RoundData& round_data);

private:
    RoundData* round_data_;
};
