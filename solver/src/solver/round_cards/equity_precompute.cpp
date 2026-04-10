#include "solver/round_cards/equity_precompute.h"

#include "solver/binary_utils/binary_utils.h"
#include "round_view/canonical_form_cards.h"

#include <essentials.hpp>

#include <array>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace std;

namespace {

constexpr array<char, 8> k_flat_equity_magic{{'F', 'L', 'E', 'Q', 'T', 'B', 'L', '1'}};

vector<float> load_flat_equity_bin(filesystem::path const& path) {
    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("EquityPrecompute::load cannot open flat_equity.bin: " + path.string());
    }
    array<char, 8> magic{};
    in.read(magic.data(), static_cast<streamsize>(magic.size()));
    if (!in || magic != k_flat_equity_magic) {
        throw runtime_error(
            "flat_equity.bin: bad magic (expected FLEQTBL1 from benchmark_flops --flat-out): " + path.string()
        );
    }
    const uint64_t n = BinaryUtils::readU64Le(in);
    if (!in) {
        throw runtime_error("flat_equity.bin: short read (count): " + path.string());
    }
    if (n > numeric_limits<size_t>::max() / sizeof(float)) {
        throw runtime_error("flat_equity.bin: count too large");
    }
    vector<float> table(static_cast<size_t>(n));
    for (uint64_t i = 0; i < n; ++i) {
        table[static_cast<size_t>(i)] = BinaryUtils::readF32Le(in);
    }
    if (!in || in.peek() != EOF) {
        throw runtime_error("flat_equity.bin: trailing garbage or short payload: " + path.string());
    }
    return table;
}

}  // namespace

EquityPrecompute EquityPrecompute::load(filesystem::path const& folder) {
    const filesystem::path mph_path = folder / "mph.bin";
    const filesystem::path flat_path = folder / "flat_equity.bin";

    EquityMph mph;
    essentials::load(mph, mph_path.string().c_str());

    vector<float> flat = load_flat_equity_bin(flat_path);
    if (flat.size() != mph.num_keys()) {
        throw runtime_error(
            "EquityPrecompute::load: flat_equity.bin count (" + to_string(flat.size()) + ") != mph num_keys (" +
            to_string(mph.num_keys()) + ")"
        );
    }
    return EquityPrecompute(std::move(flat), std::move(mph));
}

EquityPrecompute::EquityPrecompute(vector<float>&& flat_equities, EquityMph&& mph)
    : flat_equity_(std::move(flat_equities)), mph_(std::move(mph)) {
    if (flat_equity_.size() != mph_.num_keys()) {
        throw invalid_argument(
            "EquityPrecompute: flat_equities.size() must equal mph.num_keys() (" + to_string(mph_.num_keys()) + ")"
        );
    }
}

float EquityPrecompute::getFirstPlayerEquity(
    Hand const& hand0,
    Hand const& hand1,
    vector<uint8_t> const& community_cards
) const {
    const size_t nb = community_cards.size();
    if (nb != 3 && nb != 4) {
        throw invalid_argument("EquityPrecompute::getFirstPlayerEquity: expected 3 or 4 community cards");
    }
    const auto canon = CanonicalFormCards::handsAndBoardToCanonical({hand0, hand1}, community_cards);
    const size_t pack_n = 4 + canon.community_cards.size();
    vector<uint8_t> packed(pack_n);
    packed[0] = canon.hands[0].hand[0];
    packed[1] = canon.hands[0].hand[1];
    packed[2] = canon.hands[1].hand[0];
    packed[3] = canon.hands[1].hand[1];
    for (size_t i = 0; i < canon.community_cards.size(); ++i) {
        packed[4 + i] = canon.community_cards[i];
    }
    const uint64_t id = CanonicalFormCards::getCardsFormId(packed.data(), packed.size());
    const size_t idx = static_cast<size_t>(mph_(id));
    float v = flat_equity_.at(idx);
    if (canon.hands[0].original_index != 0) {
        v = 1.f - v;
    }
    return v;
}
