// pybind11 bindings for HighLevelUtils
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include "round_view/canonical_form_cards.h"
#include "high_level_utils.h"
#include "ompeval_to_ordinal.h"

namespace py = pybind11;

PYBIND11_MODULE(cpp_utils_py, m) {
	m.doc() = "Python bindings for cpp_utils HighLevelUtils";

	py::enum_<CanonicalFormCards::CanonicalFormType>(m, "CanonicalFormType")
		.value("STAGE_DEPENDENT", CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT)
		.value("STAGE_INDEPENDENT", CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT)
		.export_values();

	m.def(
		"cards_to_canonical_form",
		[](const vector<uint8_t>& cards, CanonicalFormCards::CanonicalFormType canonical_form_type) {
			const HandAndCommunityCards canon = CanonicalFormCards::cardsToCanonicalForm(
				span<const uint8_t>(cards), canonical_form_type
			);
			return vector<uint8_t>(canon.span().begin(), canon.span().end());
		},
		py::arg("cards"),
		py::arg("canonical_form_type") = CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT,
		"Map cards to suit-isomorphism canonical form (encoding: card = rank*4 + suit, 0..51).");

	m.def(
		"get_cards_form_id",
		[](const std::vector<uint8_t>& cards) {
			return CanonicalFormCards::getCardsFormId(cards.data(), cards.size());
		},
		py::arg("cards"),
		"Numeric id for a card sequence (base-52 encoding, same ordering used to pick canonical suit relabeling).");

	// Expose CombinationDist
	py::class_<utils::CombinationDist>(m, "CombinationDist")
		.def_readonly("ids", &utils::CombinationDist::ids)
		.def_readonly("counts", &utils::CombinationDist::counts);

	// Free functions
	m.def(
		"hand_idx",
		&utils::handIdx,
		py::arg("a"), py::arg("b"),
		"Compute unordered two-card combination id in [0,1325]");

	m.def(
		"compute_hand_id_distribution",
		&utils::computeHandIdDistribution,
		py::arg("hero"),
		py::arg("board") = std::vector<uint8_t>{},
		py::arg("burned") = std::vector<uint8_t>{},
		"Compute distribution of 5-card hand ordinals for remaining cards.");

	// Ompeval value -> ordinal mapping
	m.def(
		"ompeval_value_to_ordinal",
		[](uint16_t value) {
			uint16_t ord = OmpevToOrdMapper::getOrdValue(value);
			if (ord == UINT16_MAX) {
				throw std::out_of_range("No ordinal mapping for given ompeval value");
			}
			return static_cast<int>(ord);
		},
		py::arg("value"),
		"Map an ompeval 5-card hand value to its ordinal id (raises if unmapped).");

	m.def(
		"ompeval_values_to_ordinals",
		[](const std::vector<uint16_t>& values) {
			std::vector<int> ords;
			ords.reserve(values.size());
			for (auto v : values) {
				ords.push_back(static_cast<int>(OmpevToOrdMapper::getOrdValue(v)));
			}
			return ords;
		},
		py::arg("values"),
		"Vectorized mapping: returns list of ordinals (may contain UINT16_MAX for unmapped values).");
}

