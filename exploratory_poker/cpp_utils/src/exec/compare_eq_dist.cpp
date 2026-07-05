#include "high_level_utils.h"

#include <iostream>
#include <chrono>

using namespace std;


int main(int argc, char** argv) {
    vector<uint8_t> hero = {5, 6};
    vector<uint8_t> board = {0, 1, 2};
    vector<uint8_t> burned; // = {45, 46, 47, 48, 49, 50, 51};

    auto t1 = chrono::high_resolution_clock::now();
    vector<double> equity_dist_v1 = utils::computeHandEquityDistribution(hero, board, burned);
    auto t2 = chrono::high_resolution_clock::now();
    vector<double> equity_dist_v2 = utils::computeHandEquityDistributionV2(hero, board, burned);
    auto t3 = chrono::high_resolution_clock::now();

    auto duration_v1 = chrono::duration_cast<chrono::milliseconds>(t2 - t1).count();
    auto duration_v2 = chrono::duration_cast<chrono::milliseconds>(t3 - t2).count();

    cout << "V1: " << duration_v1 << " ms" << endl;
    cout << "V2: " << duration_v2 << " ms" << endl;
    cout << "V1: " << equity_dist_v1.size() << " V2: " << equity_dist_v2.size() << endl;
    for (size_t i = 0; i < equity_dist_v1.size(); i++) {
        cout << (abs(equity_dist_v1[i] - equity_dist_v2[i]) < 1e-9 ? "true" : "false") << " : ";
        cout << equity_dist_v1[i] << " " << equity_dist_v2[i] << endl;
    }
    return 0;
}