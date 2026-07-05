#include <gtl/phmap_dump.hpp>

#include "hand_data/stage.h"
#include "round_view/canonical_form_cards.h"
#include "solver/misc_utils/string_utils.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

namespace fs = filesystem;

static constexpr int kHandCards = 2;
static constexpr int kClusterIndexBytes = 4;

static uint64_t pack_cards(const uint8_t* cards, int n_cards) {
    return CanonicalFormCards::getCardsFormId(cards, static_cast<size_t>(n_cards));
}

int main(int argc, char** argv) {
    if (argc != 3) {
        cerr << "usage: " << (argc > 0 ? argv[0] : "clusters_python_bin_to_gtl")
             << " <python_cluster_bin_path> <n_board_cards>\n"
             << "\n"
             << "Input: flat records from cluster_bin.py / distribution notebooks:\n"
             << "  2 hero bytes + n_board board bytes + u32 little-endian cluster id\n"
             << "Output: gtl phmap keyed by CanonicalFormCards::getCardsFormId (base-52)\n";
        return 1;
    }

    fs::path input_path = argv[1];
    char* parse_end = nullptr;
    long n_board_long = strtol(argv[2], &parse_end, 10);
    if (parse_end == argv[2] || *parse_end != '\0' || n_board_long < 0
        || n_board_long > numeric_limits<int>::max()) {
        cerr << "n_board_cards must be a non-negative integer\n";
        return 1;
    }
    int n_board = static_cast<int>(n_board_long);

    string stage_prefix;
    try {
        stage_prefix = to_lower(to_string(stageFromNCommunityCards(n_board)));
    } catch (const invalid_argument&) {
        cerr << "n_board_cards must be 3 (flop), 4 (turn), or 5 (river)\n";
        return 1;
    }

    int n_key_bytes = kHandCards + n_board;
    if (n_key_bytes > 11) {
        cerr << "2 + n_board_cards must be <= 11 for uint64_t keys\n";
        return 1;
    }

    size_t rec_size =
        static_cast<size_t>(n_key_bytes) + kClusterIndexBytes;

    ifstream in(input_path, ios::binary);
    if (!in) {
        cerr << "cannot open input: " << input_path << '\n';
        return 1;
    }

    in.seekg(0, ios::end);
    auto file_size = static_cast<size_t>(in.tellg());
    in.seekg(0);

    if (file_size % rec_size != 0) {
        cerr << "file size " << file_size << " is not a multiple of record size "
             << rec_size << " (n_board_cards=" << n_board << ")\n";
        return 1;
    }

    size_t n_records = file_size / rec_size;
    vector<uint8_t> record(rec_size);

    gtl::flat_hash_map<uint64_t, uint32_t> table;
    table.reserve(n_records);

    uint32_t max_cluster = 0;
    bool any_cluster = false;

    for (size_t i = 0; i < n_records; ++i) {
        in.read(reinterpret_cast<char*>(record.data()),
                static_cast<streamsize>(rec_size));
        if (!in) {
            cerr << "read error at record " << i << '\n';
            return 1;
        }
        uint64_t key = pack_cards(record.data(), n_key_bytes);
        uint8_t* cl = record.data() + n_key_bytes;

        uint32_t cluster =
            static_cast<uint32_t>(cl[0])
            | (static_cast<uint32_t>(cl[1]) << 8)
            | (static_cast<uint32_t>(cl[2]) << 16)
            | (static_cast<uint32_t>(cl[3]) << 24);

        if (!any_cluster || cluster > max_cluster) {
            max_cluster = cluster;
            any_cluster = true;
        }
        table[key] = cluster;
    }

    uint64_t k_clusters =
        any_cluster ? static_cast<uint64_t>(max_cluster) + 1U : 0U;

    fs::path out_path = input_path.parent_path()
        / (stage_prefix + "_clusters_k" + to_string(k_clusters) + ".bin");

    {
        gtl::BinaryOutputArchive ar_out(out_path.string().c_str());
        if (!table.phmap_dump(ar_out)) {
            cerr << "phmap_dump failed\n";
            return 1;
        }
    }

    cout << "wrote " << out_path << " (" << table.size() << " entries)\n";
    return 0;
}
