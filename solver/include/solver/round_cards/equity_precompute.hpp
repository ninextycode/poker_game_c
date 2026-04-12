#pragma once

#include "solver/round_cards/equity_precompute.h"
#include "solver/binary_utils/binary_utils.h"
#include "round_view/canonical_form_cards.h"

#include <essentials.hpp>

#include <array>
#include <concepts>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace std;

namespace {

constexpr array<char, 8> k_flat_equity_magic{{'F', 'L', 'E', 'Q', 'T', 'B', 'L', '1'}};

uint64_t read_flat_equity_header(ifstream& in, filesystem::path const& path) {
    BinaryUtils::readExpectMagic8(
        in,
        k_flat_equity_magic,
        "flat_equity: bad magic (expected FLEQTBL1): " + path.string()
    );
    const uint64_t n = BinaryUtils::readU64(in);
    if (!in) {
        throw runtime_error("flat_equity: short read (count): " + path.string());
    }
    return n;
}

vector<float> load_flat_equity_f32_payload(filesystem::path const& path) {
    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("EquityPrecompute::load cannot open: " + path.string());
    }
    const uint64_t n = read_flat_equity_header(in, path);
    if (n > numeric_limits<size_t>::max() / sizeof(float)) {
        throw runtime_error("flat_equity: count too large: " + path.string());
    }
    const size_t n_sz = static_cast<size_t>(n);
    vector<float> table(n_sz);
    const streamsize nbytes = static_cast<streamsize>(n_sz * sizeof(float));
    in.read(reinterpret_cast<char*>(table.data()), nbytes);
    if (!in || in.gcount() != nbytes) {
        throw runtime_error("flat_equity: short read (f32 payload): " + path.string());
    }
    BinaryUtils::ensureNoTrailingData(in, "flat_equity: trailing garbage or short payload: " + path.string());
    return table;
}

vector<_Float16> load_flat_equity_f16_payload(filesystem::path const& path) {
    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("EquityPrecompute::load cannot open: " + path.string());
    }
    const uint64_t n = read_flat_equity_header(in, path);
    if (n > numeric_limits<size_t>::max() / sizeof(_Float16)) {
        throw runtime_error("flat_equity_f16: count too large: " + path.string());
    }
    const size_t n_sz = static_cast<size_t>(n);
    vector<_Float16> table(n_sz);
    const streamsize nbytes = static_cast<streamsize>(n_sz * sizeof(_Float16));
    in.read(reinterpret_cast<char*>(table.data()), nbytes);
    if (!in || in.gcount() != nbytes) {
        throw runtime_error("flat_equity_f16: short read (f16 payload): " + path.string());
    }
    BinaryUtils::ensureNoTrailingData(in, "flat_equity_f16: trailing garbage or short payload: " + path.string());
    return table;
}

}  // namespace

template <FloatType F>
EquityPrecompute<F> EquityPrecompute<F>::load(filesystem::path const& folder) {
    const filesystem::path mph_path = folder / "mph.bin";
    const filesystem::path flat_f32_path = folder / "flat_equity.bin";
    const filesystem::path flat_f16_path = folder / "flat_equity_f16.bin";

    EquityMph mph;
    essentials::load(mph, mph_path.string().c_str());

    vector<F> flat;
    if constexpr (same_as<F, _Float16>) {
        if (!filesystem::exists(flat_f16_path)) {
            throw runtime_error(
                "EquityPrecompute::load: missing flat_equity_f16.bin (required for F16 storage): " +
                flat_f16_path.string()
            );
        }
        flat = load_flat_equity_f16_payload(flat_f16_path);
    } else {
        flat = load_flat_equity_f32_payload(flat_f32_path);
    }
    if (flat.size() != mph.num_keys()) {
        throw runtime_error(
            "EquityPrecompute::load: flat equity count (" + to_string(flat.size()) + ") != mph num_keys (" +
            to_string(mph.num_keys()) + ")"
        );
    }
    return EquityPrecompute(move(flat), move(mph));
}

template <FloatType F>
EquityPrecompute<F>::EquityPrecompute(vector<F>&& flat_equities, EquityMph&& mph)
    : flat_equity_(move(flat_equities)), mph_(move(mph)) {
    if (flat_equity_.size() != mph_.num_keys()) {
        throw invalid_argument(
            "EquityPrecompute: flat_equities.size() must equal mph.num_keys() (" + to_string(mph_.num_keys()) + ")"
        );
    }
}

template <FloatType F>
float EquityPrecompute<F>::getFirstPlayerEquity(
    Hand const& hand0,
    Hand const& hand1,
    vector<uint8_t> const& community_cards
) const {
    const size_t nb = community_cards.size();
    if (nb != 3 && nb != 4) {
        throw invalid_argument("EquityPrecompute::getFirstPlayerEquity: expected 3 or 4 community cards");
    }
    const auto canon = CanonicalFormCards::handsAndBoardToCanonical(
        {hand0, hand1}, community_cards,
        CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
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
    const size_t idx = size_t(mph_(id));
    float v{flat_equity_.at(idx)};
    if (canon.hands[0].original_index != 0) {
        v = 1.f - v;
    }
    return v;
}
