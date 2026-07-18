#pragma once

#include "solver/round_cards/equity_precompute.h"
#include "solver/serialization/binary_utils.h"
#include "round_view/canonical_form_cards.h"

#include <essentials.hpp>

#include <array>
#include <concepts>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace std;

namespace {

constexpr array<char, 8> k_flat_equity_magic{{'F', 'L', 'E', 'Q', 'T', 'B', 'L', '1'}};

uint64_t read_flat_equity_header(ifstream& in, filesystem::path const& path) {
    BinaryUtils::readExpectMagic8(
        in,
        k_flat_equity_magic,
        "flat_equity: bad magic (expected FLEQTBL1): " + path.string()
    );
    const uint64_t n = BinaryUtils::read<uint64_t>(in);
    if (!in) {
        throw runtime_error("flat_equity: short read (count): " + path.string());
    }
    return n;
}

template <class T>
struct FlatEquityPayloadMeta;

template <>
struct FlatEquityPayloadMeta<float> {
    static constexpr string_view prefix{"flat_equity_f32"};
    static constexpr string_view scalar{"f32"};
};

template <>
struct FlatEquityPayloadMeta<_Float16> {
    static constexpr string_view prefix{"flat_equity_f16"};
    static constexpr string_view scalar{"f16"};
};

template <>
struct FlatEquityPayloadMeta<uint16_t> {
    static constexpr string_view prefix{"flat_equity_u16"};
    static constexpr string_view scalar{"u16"};
};

template <FloatType T>
vector<T> load_flat_equity_payload(filesystem::path const& path) {
    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("EquityPrecompute::load cannot open: " + path.string());
    }
    const uint64_t n = read_flat_equity_header(in, path);
    if (n > numeric_limits<size_t>::max() / sizeof(T)) {
        throw runtime_error(string(FlatEquityPayloadMeta<T>::prefix) + ": count too large: " + path.string());
    }
    const size_t n_sz = static_cast<size_t>(n);
    vector<T> table(n_sz);
    const streamsize nbytes = static_cast<streamsize>(n_sz * sizeof(T));
    in.read(reinterpret_cast<char*>(table.data()), nbytes);
    if (!in || in.gcount() != nbytes) {
        throw runtime_error(
            string(FlatEquityPayloadMeta<T>::prefix) + ": short read (" + string(FlatEquityPayloadMeta<T>::scalar) +
            " payload): " + path.string()
        );
    }
    BinaryUtils::ensureNoTrailingData(
        in,
        string(FlatEquityPayloadMeta<T>::prefix) + ": trailing garbage or short payload: " + path.string()
    );
    return table;
}

template <FloatType F>
constexpr float flat_equity_storage_to_float(F const& x) noexcept {
    if constexpr (same_as<F, float>) {
        return x;
    } else if constexpr (same_as<F, _Float16>) {
        return static_cast<float>(x);
    } else if constexpr (same_as<F, uint16_t>) {
        constexpr float den = static_cast<float>(numeric_limits<uint16_t>::max());
        return static_cast<float>(x) / den;
    }
}

}  // namespace

template <FloatType F>
EquityPrecompute<F> EquityPrecompute<F>::load(filesystem::path const& folder) {
    const filesystem::path mph_path = folder / "mph.bin";
    const filesystem::path flat_f32_path = folder / "flat_equity_f32.bin";
    const filesystem::path flat_f16_path = folder / "flat_equity_f16.bin";
    const filesystem::path flat_u16_path = folder / "flat_equity_u16.bin";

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
        flat = load_flat_equity_payload<_Float16>(flat_f16_path);
    } else if constexpr (same_as<F, uint16_t>) {
        if (!filesystem::exists(flat_u16_path)) {
            throw runtime_error(
                "EquityPrecompute::load: missing flat_equity_u16.bin (required for U16 storage): " +
                flat_u16_path.string()
            );
        }
        flat = load_flat_equity_payload<uint16_t>(flat_u16_path);
    } else {
        if (!filesystem::exists(flat_f32_path)) {
            throw runtime_error(
                "EquityPrecompute::load: missing flat_equity_f32.bin (required for float storage): " +
                flat_f32_path.string()
            );
        }
        flat = load_flat_equity_payload<float>(flat_f32_path);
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
    const Hand& hand0,
    const Hand& hand1,
    span<const uint8_t> community_cards,
    bool is_canonical
) const {
    const size_t nb = community_cards.size();
    if (nb != 0 && nb != 3 && nb != 4) {
        throw invalid_argument("EquityPrecompute::getFirstPlayerEquity: expected 0, 3, or 4 community cards");
    }

    const size_t pack_n = 4 + nb;
    vector<uint8_t> packed(pack_n);
    bool swap_first_player = false;

    if (is_canonical) {
        packed[0] = hand0[0];
        packed[1] = hand0[1];
        packed[2] = hand1[0];
        packed[3] = hand1[1];
        for (size_t i = 0; i < nb; ++i) {
            packed[4 + i] = community_cards[i];
        }
    } else {
        // TODO update when canonical form is using span
        vector<uint8_t> community_vec(community_cards.begin(), community_cards.end());
        const auto canon = CanonicalFormCards::handsAndBoardToCanonical(
            {hand0, hand1}, community_vec,
            CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
        packed.resize(4 + canon.community_cards.size());
        packed[0] = canon.hands[0].hand[0];
        packed[1] = canon.hands[0].hand[1];
        packed[2] = canon.hands[1].hand[0];
        packed[3] = canon.hands[1].hand[1];
        for (size_t i = 0; i < canon.community_cards.size(); ++i) {
            packed[4 + i] = canon.community_cards[i];
        }

        swap_first_player = canon.hands[0].original_index != 0;
    }

    const uint64_t id = CanonicalFormCards::getCardsFormId(packed.data(), packed.size());
    const size_t idx = size_t(mph_(id));
    float v = flat_equity_storage_to_float(flat_equity_.at(idx));

    if (swap_first_player) {
        v = 1.f - v;
    }
    return v;
}
