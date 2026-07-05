#include <gtl/phmap_dump.hpp>

#include "round_view/canonical_form_cards.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

using namespace std;

namespace fs = filesystem;

static constexpr int kHandCards = 2;
static constexpr int kClusterIndexBytes = 4;

static uint64_t pack_cards_byte_key(const uint8_t* cards, int n_cards) {
    uint64_t k = 0;
    for (int i = 0; i < n_cards; ++i) {
        k |= static_cast<uint64_t>(cards[i]) << (8 * i);
    }
    return k;
}

static void unpack_byte_key(uint64_t key, int n_cards, uint8_t* cards_out) {
    for (int i = 0; i < n_cards; ++i) {
        cards_out[i] = static_cast<uint8_t>((key >> (8 * i)) & 0xffu);
    }
}

static uint64_t pack_cards_base52_key(const uint8_t* cards, int n_cards) {
    return CanonicalFormCards::getCardsFormId(cards, static_cast<size_t>(n_cards));
}

static uint32_t read_cluster_index(const uint8_t* p) {
    return static_cast<uint32_t>(p[0])
        | (static_cast<uint32_t>(p[1]) << 8)
        | (static_cast<uint32_t>(p[2]) << 16)
        | (static_cast<uint32_t>(p[3]) << 24);
}

static bool convert_cluster_bin(
    const fs::path& input_path,
    int n_board,
    gtl::flat_hash_map<uint64_t, uint32_t>& table_out,
    uint32_t& max_cluster_out
) {
    int n_key_bytes = kHandCards + n_board;
    size_t rec_size = static_cast<size_t>(n_key_bytes) + kClusterIndexBytes;

    ifstream in(input_path, ios::binary);
    if (!in) {
        cerr << "cannot open input: " << input_path << '\n';
        return false;
    }

    in.seekg(0, ios::end);
    auto file_size = static_cast<size_t>(in.tellg());
    in.seekg(0);

    if (file_size % rec_size != 0) {
        cerr << "file size " << file_size << " is not a multiple of record size "
             << rec_size << " (n_board_cards=" << n_board << ")\n";
        return false;
    }

    size_t n_records = file_size / rec_size;
    vector<uint8_t> record(rec_size);
    table_out.reserve(n_records);

    max_cluster_out = 0;
    bool any_cluster = false;

    for (size_t i = 0; i < n_records; ++i) {
        in.read(reinterpret_cast<char*>(record.data()),
                static_cast<streamsize>(rec_size));
        if (!in) {
            cerr << "read error at record " << i << '\n';
            return false;
        }

        uint64_t key = pack_cards_base52_key(record.data(), n_key_bytes);
        uint32_t cluster = read_cluster_index(record.data() + n_key_bytes);

        if (!any_cluster || cluster > max_cluster_out) {
            max_cluster_out = cluster;
            any_cluster = true;
        }
        table_out[key] = cluster;
    }

    return true;
}

static bool convert_gtl_byte_keys(
    const fs::path& input_path,
    int n_key_bytes,
    gtl::flat_hash_map<uint64_t, uint32_t>& table_out,
    uint32_t& max_cluster_out
) {
    gtl::flat_hash_map<uint64_t, uint32_t> old_table;
    gtl::BinaryInputArchive ar_in(input_path.string().c_str());
    if (!old_table.phmap_load(ar_in)) {
        cerr << "phmap_load failed: " << input_path << '\n';
        return false;
    }

    table_out.reserve(old_table.size());
    max_cluster_out = 0;
    bool any_cluster = false;

    vector<uint8_t> cards(static_cast<size_t>(n_key_bytes));

    for (const auto& [old_key, cluster] : old_table) {
        unpack_byte_key(old_key, n_key_bytes, cards.data());
        uint64_t new_key = pack_cards_base52_key(cards.data(), n_key_bytes);

        if (!any_cluster || cluster > max_cluster_out) {
            max_cluster_out = cluster;
            any_cluster = true;
        }
        table_out[new_key] = cluster;
    }

    if (!any_cluster) {
        max_cluster_out = 0;
    }

    return true;
}

static void print_usage(const char* prog) {
    cerr << "usage: " << prog
         << " [--from-gtl] <input_path> <n_board_cards> [output_path]\n"
         << "\n"
         << "Re-key cluster maps from little-endian byte packing to base-52 ids\n"
         << "(CanonicalFormCards::getCardsFormId on canonical card bytes).\n"
         << "\n"
         << "  default input: python cluster bin (see cluster_bin.py; 2 hero + n_board + u32 cluster)\n"
         << "  --from-gtl:    input is phmap dump keyed by byte-packed uint64\n"
         << "  output:        <stem>_b52_gtl_k<N>.bin next to input, or output_path\n";
}

int main(int argc, char** argv) {
    bool from_gtl = false;
    int argi = 1;
    if (argi < argc && string(argv[argi]) == "--from-gtl") {
        from_gtl = true;
        ++argi;
    }

    if (argc - argi < 2 || argc - argi > 3) {
        print_usage(argc > 0 ? argv[0] : "clusters_rekey_base52");
        return 1;
    }

    fs::path input_path = argv[argi];
    char* parse_end = nullptr;
    long n_board_long = strtol(argv[argi + 1], &parse_end, 10);
    if (parse_end == argv[argi + 1] || *parse_end != '\0' || n_board_long < 0
        || n_board_long > numeric_limits<int>::max()) {
        cerr << "n_board_cards must be a non-negative integer\n";
        return 1;
    }
    int n_board = static_cast<int>(n_board_long);
    int n_key_bytes = kHandCards + n_board;

    gtl::flat_hash_map<uint64_t, uint32_t> table;
    uint32_t max_cluster = 0;

    bool ok = from_gtl
        ? convert_gtl_byte_keys(input_path, n_key_bytes, table, max_cluster)
        : convert_cluster_bin(input_path, n_board, table, max_cluster);
    if (!ok) {
        return 1;
    }

    uint64_t k_clusters = static_cast<uint64_t>(max_cluster) + 1U;

    fs::path out_path;
    if (argc - argi == 3) {
        out_path = argv[argi + 2];
    } else {
        out_path = input_path.parent_path()
            / (input_path.stem().string() + "_b52_gtl_k" + to_string(k_clusters)
               + input_path.extension().string());
    }

    {
        gtl::BinaryOutputArchive ar_out(out_path.string().c_str());
        if (!table.phmap_dump(ar_out)) {
            cerr << "phmap_dump failed\n";
            return 1;
        }
    }

    cout << "wrote " << out_path << " (" << table.size() << " entries, k=" << k_clusters
         << ", key_bytes=" << n_key_bytes << ")\n";
    return 0;
}
