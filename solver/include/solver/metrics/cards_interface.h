#pragma once

#include <concepts>
#include <cstdint>
#include <vector>
#include "hand_data/stage.h"

using namespace std;

template <typename CI>
concept CardsInterfaceConcept = requires(const CI& a, Stage stage) {
    { a.getStageIndepCanonicalId(stage) } -> convertible_to<uint64_t>;
    { a.getStageDepCanonicalId(stage) } -> convertible_to<uint64_t>;
    { a.getStageIndepCanonicalCards(stage) } -> same_as<const vector<uint8_t>&>;
    { a.getStageDepCanonicalCards(stage) } -> same_as<const vector<uint8_t>&>;
};

class CardsInterface {
public:
    virtual ~CardsInterface() = default;
    virtual uint64_t getStageIndepCanonicalId(Stage stage) const = 0;
    virtual uint64_t getStageDepCanonicalId(Stage stage) const = 0;
    virtual const vector<uint8_t>& getStageIndepCanonicalCards(Stage stage) const = 0;
    virtual const vector<uint8_t>& getStageDepCanonicalCards(Stage stage) const = 0;
};

static_assert(CardsInterfaceConcept<CardsInterface>);