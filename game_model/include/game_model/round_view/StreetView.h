#pragma once

#include "game_model/round_view/RoundData.h"
class StreetView {
public:
    explicit StreetView(RoundData& round_data);
    RoundData& data();
    const RoundData& data() const;

private:
    RoundData& round_data_;
};
