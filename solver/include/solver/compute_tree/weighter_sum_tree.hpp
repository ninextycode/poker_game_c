#pragma once

#include "solver/compute_tree/weighted_sum_tree.h"
#include "solver/compute_tree/utils.h"

using namespace std;

template<typename V>
V WeightedSumNode<V>::evaluate() const {
    V result = V();

    for (size_t i = 0; i < children_.size(); i++) {
        const auto& child = children_[i];
        const bool is_node = holds_alternative<shared_ptr<WeightedSumNode<V>>>(child);

        const V child_value = is_node
            ? get<shared_ptr<WeightedSumNode<V>>>(child)->evaluate()
            : get<V>(child);

        compute_utils::accumulate(result, child_value, weights_[i]);
    }
    return result;
}

template<typename V>
void WeightedSumNode<V>::addNodeChild(WeightedSumNode<V> child, double weight) {
    addNodeChild(make_shared<WeightedSumNode<V>>(std::move(child)), weight);
}

template<typename V>
void WeightedSumNode<V>::addNodeChild(shared_ptr<WeightedSumNode<V>> child, double weight) {
    children_.push_back(std::move(child));
    weights_.push_back(weight);
}

template<typename V>
void WeightedSumNode<V>::addValueChild(V value, double weight) {
    children_.push_back(std::move(value));
    weights_.push_back(weight);
}
