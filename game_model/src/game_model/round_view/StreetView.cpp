#include "game_model/round_view/StreetView.h"


StreetView::StreetView(RoundData& round_data)
    : round_data_(round_data) {
}

RoundData& StreetView::data() {
    return round_data_;
}

const RoundData& StreetView::data() const {
    return round_data_;
}
