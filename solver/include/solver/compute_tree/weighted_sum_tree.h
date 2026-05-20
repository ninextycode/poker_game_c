#pragma once

#include <memory>
#include <vector>
#include <variant>

using namespace std;

template<typename V>
class WeightedSumNode {
public:
    WeightedSumNode() = default;
    ~WeightedSumNode() = default;

    V evaluate() const;

    void addNodeChild(WeightedSumNode<V> child, double weight);
    void addNodeChild(shared_ptr<WeightedSumNode<V>> child, double weight);
    void addValueChild(V value, double weight);

private:
    vector<variant<shared_ptr<WeightedSumNode<V>>, V>> children_;

    vector<double> weights_;
};


using WeightedSumNodeDouble = WeightedSumNode<double>;
using WeightedSumNodeVector = WeightedSumNode<vector<double>>;

#include "solver/compute_tree/weighter_sum_tree.hpp"