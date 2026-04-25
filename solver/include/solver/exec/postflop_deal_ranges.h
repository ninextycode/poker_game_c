#pragma once

#include <string>
#include <unordered_map>

/**
 * Preflop weighted ranges for the 6-max postflop line used by
 * `hollow_mccfr_track_postflop` (and tests): UTG open vs BB flat (capped).
 */
inline std::unordered_map<std::string, double> makeUtgOpenRangeWeights() {
    std::unordered_map<std::string, double> data;
    data["66"] = 0.25;
    data["77"] = 1;
    data["88"] = 1;
    data["98s"] = 0.25;
    data["99"] = 1;
    data["A3s"] = 1;
    data["A4s"] = 1;
    data["A5s"] = 1;
    data["A6s"] = 1;
    data["A7s"] = 1;
    data["A8o"] = 0.25;
    data["A8s"] = 1;
    data["A9o"] = 0.75;
    data["A9s"] = 1;
    data["AA"] = 1;
    data["AJo"] = 1;
    data["AJs"] = 1;
    data["AKo"] = 1;
    data["AKs"] = 1;
    data["AQo"] = 1;
    data["AQs"] = 1;
    data["ATo"] = 1;
    data["ATs"] = 1;
    data["J9s"] = 1;
    data["JJ"] = 1;
    data["JTs"] = 1;
    data["K6s"] = 0.2;
    data["K7s"] = 1;
    data["K8s"] = 1;
    data["K9s"] = 1;
    data["KJo"] = 1;
    data["KJs"] = 1;
    data["KK"] = 1;
    data["KQo"] = 1;
    data["KQs"] = 1;
    data["KTo"] = 0.4;
    data["KTs"] = 1;
    data["Q8s"] = 1;
    data["Q9s"] = 1;
    data["QJo"] = 1;
    data["QJs"] = 1;
    data["QQ"] = 1;
    data["QTo"] = 0.25;
    data["QTs"] = 1;
    data["T9s"] = 1;
    data["TT"] = 1;
    return data;
}

/** BTN flat call (no 3-bet component): wider but capped. */
inline std::unordered_map<std::string, double> makeBBCallCappedRangeWeights() {
    std::unordered_map<std::string, double> data;
    data["22"] = 1;
    data["32s"] = 1;
    data["33"] = 1;
    data["42s"] = 1;
    data["43s"] = 1;
    data["44"] = 1;
    data["52s"] = 1;
    data["53s"] = 1;
    data["54o"] = 0.15;
    data["54s"] = 1;
    data["55"] = 0.55;
    data["62s"] = 1;
    data["63s"] = 1;
    data["64s"] = 1;
    data["65o"] = 0.2;
    data["65s"] = 1;
    data["66"] = 1;
    data["73s"] = 1;
    data["74s"] = 1;
    data["75s"] = 1;
    data["76o"] = 0.5;
    data["76s"] = 1;
    data["77"] = 1;
    data["84s"] = 1;
    data["85s"] = 1;
    data["86s"] = 1;
    data["87o"] = 0.3;
    data["87s"] = 1;
    data["88"] = 0.15;
    data["93s"] = 0.5;
    data["95s"] = 1;
    data["96s"] = 1;
    data["97s"] = 1;
    data["98o"] = 0.35;
    data["98s"] = 1;
    data["A2s"] = 1;
    data["A3s"] = 1;
    data["A4o"] = 0.25;
    data["A4s"] = 1;
    data["A5o"] = 0.5;
    data["A5s"] = 0.35;
    data["A6s"] = 1;
    data["A7s"] = 1;
    data["A8o"] = 0.5;
    data["A8s"] = 1;
    data["A9o"] = 0.85;
    data["A9s"] = 1;
    data["AJo"] = 1;
    data["AJs"] = 1;
    data["ATo"] = 1;
    data["ATs"] = 0.66;
    data["J3s"] = 0.1;
    data["J4s"] = 1;
    data["J5s"] = 1;
    data["J6s"] = 1;
    data["J7s"] = 1;
    data["J8s"] = 1;
    data["J9s"] = 1;
    data["JTo"] = 1;
    data["K2s"] = 1;
    data["K3s"] = 1;
    data["K4s"] = 1;
    data["K5s"] = 1;
    data["K6s"] = 1;
    data["K7s"] = 1;
    data["K8s"] = 1;
    data["K9o"] = 0.2;
    data["K9s"] = 1;
    data["KJo"] = 1;
    data["KJs"] = 0.35;
    data["KQo"] = 1;
    data["KQs"] = 1;
    data["KTo"] = 0.9;
    data["KTs"] = 0.35;
    data["Q2s"] = 1;
    data["Q3s"] = 1;
    data["Q4s"] = 1;
    data["Q5s"] = 1;
    data["Q6s"] = 1;
    data["Q7s"] = 1;
    data["Q8s"] = 1;
    data["Q9s"] = 1;
    data["QJo"] = 0.75;
    data["QJs"] = 1;
    data["QTo"] = 0.85;
    data["QTs"] = 1;
    data["T3s"] = 0.25;
    data["T4s"] = 0.8;
    data["T5s"] = 0.8;
    data["T6s"] = 1;
    data["T7s"] = 1;
    data["T8s"] = 1;
    data["T9o"] = 0.3;
    data["T9s"] = 1;
    return data;
}
