#include "hand_data/card.h"
#include "hand_data/hand.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <optional>
#include <omp.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace std;

namespace {

constexpr array<char, 8> k_boards_in_magic{{'2', 'P', 'B', 'R', 'D', 'V', '0', '1'}};
constexpr array<char, 8> k_2pfc_magic{{'2', 'P', 'F', 'C', 'A', 'N', 'v', '3'}};

uint64_t read_u64_le(istream& in) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        const int ch = in.get();
        if (ch == EOF) {
            throw runtime_error("unexpected EOF reading u64");
        }
        v |= static_cast<uint64_t>(static_cast<unsigned char>(static_cast<char>(ch))) << (8 * i);
    }
    return v;
}

void write_u64_le(ostream& o, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        o.put(static_cast<char>((v >> (8 * i)) & 0xff));
    }
}

Hand handFromLabel4(const string& four) {
    if (four.size() != 4) {
        throw invalid_argument("hand label must be 4 characters (two cards)");
    }
    return Hand{
        Card::cardStringToIndex(four.substr(0, 2)),
        Card::cardStringToIndex(four.substr(2, 2))
    };
}

/** Parses `boards_XXXX_YYYY.bin` where each XXXX is two adjacent 2-char cards. */
pair<Hand, Hand> parseBoardsStem(const string& stem) {
    constexpr string_view pref{"boards_"};
    if (stem.size() < pref.size() + 4 + 1 + 4 || stem.compare(0, pref.size(), pref) != 0) {
        throw invalid_argument("expected filename stem boards_HHHH_HHHH");
    }
    const string mid = stem.substr(pref.size());
    if (mid.size() != 9 || mid[4] != '_') {
        throw invalid_argument("bad boards filename layout (want boards_HHHH_HHHH)");
    }
    const Hand h1 = handFromLabel4(mid.substr(0, 4));
    const Hand h2 = handFromLabel4(mid.substr(5, 4));
    const bool dup =
        h1[0] == h2[0] || h1[0] == h2[1] || h1[1] == h2[0] || h1[1] == h2[1];
    if (dup) {
        throw invalid_argument("hole labels in filename overlap");
    }
    return {h1, h2};
}

void readAndValidateHeader(ifstream& in, const filesystem::path& path, optional<uint8_t>& k_out) {
    array<char, 8> magic{};
    in.read(magic.data(), static_cast<streamsize>(magic.size()));
    if (in.gcount() != static_cast<streamsize>(magic.size()) || magic != k_boards_in_magic) {
        throw runtime_error("bad magic in " + path.string());
    }
    const int kch = in.get();
    if (kch == EOF) {
        throw runtime_error("truncated file (k): " + path.string());
    }
    const auto k = static_cast<uint8_t>(static_cast<unsigned char>(static_cast<char>(kch)));
    if (k > 5) {
        throw runtime_error("k > 5 in " + path.string());
    }
    if (k_out.has_value() && *k_out != k) {
        throw runtime_error(
            "inconsistent board count k across files (expected " + to_string(static_cast<int>(*k_out)) + " got "
            + to_string(static_cast<int>(k)) + " in " + path.string()
        );
    }
    k_out = k;
}

void appendHuRecord(vector<uint8_t>& chunk, const Hand& h1, const Hand& h2, const uint8_t* board, size_t k) {
    chunk.push_back(h1[0]);
    chunk.push_back(h1[1]);
    chunk.push_back(h2[0]);
    chunk.push_back(h2[1]);
    for (size_t i = 0; i < k; ++i) {
        chunk.push_back(board[i]);
    }
}

struct FileSlice {
    filesystem::path path;
    Hand h1{};
    Hand h2{};
    uint64_t n_rows = 0;
    uint64_t blob_offset = 0;
    uint8_t k = 0;
};

void fillSliceFromFile(uint8_t* blob_base, const FileSlice& s) {
    uint8_t* dest = blob_base + s.blob_offset;
    ifstream in(s.path, ios::binary);
    if (!in.good()) {
        throw runtime_error("cannot open: " + s.path.string());
    }
    optional<uint8_t> k_read;
    readAndValidateHeader(in, s.path, k_read);
    if (*k_read != s.k) {
        throw runtime_error("header k mismatch re-reading " + s.path.string());
    }
    const uint64_t n = read_u64_le(in);
    if (n != s.n_rows) {
        throw runtime_error("row count mismatch re-reading " + s.path.string());
    }
    vector<uint8_t> row(s.k);
    for (uint64_t r = 0; r < n; ++r) {
        if (s.k > 0) {
            in.read(reinterpret_cast<char*>(row.data()), static_cast<streamsize>(s.k));
            if (static_cast<size_t>(in.gcount()) != s.k) {
                throw runtime_error("short read in " + s.path.string());
            }
        }
        *dest++ = s.h1[0];
        *dest++ = s.h1[1];
        *dest++ = s.h2[0];
        *dest++ = s.h2[1];
        for (size_t i = 0; i < s.k; ++i) {
            *dest++ = row[i];
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{"Merge 2PBRDV01 per-preflop board blobs into a single 2PFCANv3 file (count_player_states format)"};
    string input_dir;
    string output_file;
    bool in_memory = false;
    optional<int> num_threads;
    app.add_option("-i,--input", input_dir, "Directory containing boards_*.bin files")->required();
    app.add_option("-o,--output", output_file, "Path of merged 2PFCANv3 blob")->required();
    app.add_flag(
        "--in-memory",
        in_memory,
        "Preallocate full payload, read input files in parallel (OpenMP), then write once (RAM ~ merged size)"
    );
    app.add_option(
           "-j,--jobs",
           num_threads,
           "OpenMP threads for --in-memory parallel read (default: implementation / OMP_NUM_THREADS)")
        ->check(CLI::PositiveNumber);
    CLI11_PARSE(app, argc, argv);

    try {
    const filesystem::path in_path{input_dir};
    error_code ec;
    if (!filesystem::exists(in_path, ec) || !filesystem::is_directory(in_path, ec)) {
        cerr << "merge_states_per_preflop: --input must be an existing directory\n";
        return 1;
    }

    vector<filesystem::path> files;
    for (const filesystem::directory_entry& ent : filesystem::directory_iterator(in_path, ec)) {
        if (ec) {
            cerr << "merge_states_per_preflop: directory iteration: " << ec.message() << '\n';
            return 1;
        }
        if (!ent.is_regular_file(ec)) {
            continue;
        }
        const string name = ent.path().filename().string();
        const bool is_bin = name.size() >= 4 && name.compare(name.size() - 4, 4, ".bin") == 0;
        if (name.size() >= 7 && name.compare(0, 7, "boards_") == 0 && is_bin) {
            files.push_back(ent.path());
        }
    }
    if (files.empty()) {
        cerr << "merge_states_per_preflop: no boards_*.bin files in " << in_path.string() << '\n';
        return 1;
    }
    sort(files.begin(), files.end());

    const size_t n_files = files.size();
    const size_t log_stride = max<size_t>(1, n_files / 100);
    cerr << "[merge_states_per_preflop] merging " << n_files << " boards_*.bin files\n";

    const filesystem::path out_path{output_file};
    if (const filesystem::path parent = out_path.parent_path(); !parent.empty()) {
        filesystem::create_directories(parent, ec);
        if (ec) {
            cerr << "merge_states_per_preflop: cannot create parent dirs: " << ec.message() << '\n';
            return 1;
        }
    }

    if (in_memory) {
        if (num_threads.has_value()) {
            omp_set_num_threads(*num_threads);
        }

        vector<FileSlice> slices;
        slices.reserve(n_files);
        optional<uint8_t> k_community;
        uint64_t total_rows = 0;
        uint64_t payload_size = 0;

        for (size_t fi = 0; fi < n_files; ++fi) {
            const filesystem::path& fp = files[fi];
            const string stem = fp.stem().string();
            Hand hh1;
            Hand hh2;
            try {
                tie(hh1, hh2) = parseBoardsStem(stem);
            } catch (const exception& ex) {
                throw runtime_error(fp.string() + ": " + ex.what());
            }

            ifstream in(fp, ios::binary);
            if (!in.good()) {
                throw runtime_error("cannot open: " + fp.string());
            }
            readAndValidateHeader(in, fp, k_community);
            const uint64_t n = read_u64_le(in);
            const uint8_t k = *k_community;
            slices.push_back(FileSlice{fp, hh1, hh2, n, payload_size, k});
            const uint64_t row_bytes = 4 + static_cast<uint64_t>(k);
            payload_size += n * row_bytes;
            total_rows += n;

            const size_t done = fi + 1;
            if (done % log_stride == 0 || done == n_files) {
                cerr << "[merge_states_per_preflop] sized " << done << '/' << n_files << " files, " << total_rows
                     << " rows, " << payload_size << " payload bytes\n";
            }
        }

        if (!k_community.has_value()) {
            throw runtime_error("internal: k_community unset");
        }

        vector<uint8_t> blob;
        try {
            blob.resize(static_cast<size_t>(payload_size));
        } catch (const bad_alloc&) {
            throw runtime_error(
                "cannot allocate " + to_string(payload_size) + " bytes for --in-memory payload (out of memory)"
            );
        }

        cerr << "[merge_states_per_preflop] parallel read into buffer (" << slices.size() << " files)...\n";

        mutex first_err_mu;
        optional<string> first_err;
        atomic<uint64_t> loaded_files{0};

        #pragma omp parallel for schedule(dynamic, 1)
        for (ptrdiff_t si = 0; si < static_cast<ptrdiff_t>(slices.size()); ++si) {
            try {
                fillSliceFromFile(blob.data(), slices[static_cast<size_t>(si)]);
                const uint64_t done = loaded_files.fetch_add(1, memory_order_relaxed) + 1;
                if (done % log_stride == 0 || done == static_cast<uint64_t>(n_files)) {
                    #pragma omp critical(merge_states_per_preflop_load_log)
                    {
                        cerr << "[merge_states_per_preflop] load progress " << done << '/' << n_files
                             << " files into buffer\n";
                    }
                }
            } catch (const exception& ex) {
                lock_guard<mutex> lock(first_err_mu);
                if (!first_err.has_value()) {
                    first_err = string(ex.what());
                }
            }
        }

        if (first_err.has_value()) {
            throw runtime_error(*first_err);
        }

        ofstream out(out_path, ios::binary);
        if (!out.good()) {
            cerr << "merge_states_per_preflop: cannot open for write: " << out_path.string() << '\n';
            return 1;
        }
        out.write(k_2pfc_magic.data(), static_cast<streamsize>(k_2pfc_magic.size()));
        out.put(static_cast<char>(static_cast<unsigned char>(2)));
        out.put(static_cast<char>(*k_community));
        write_u64_le(out, total_rows);
        cerr << "[merge_states_per_preflop] writing output (" << blob.size() << " payload bytes)...\n";
        out.write(reinterpret_cast<const char*>(blob.data()), static_cast<streamsize>(blob.size()));
        out.close();

        if (!out.good()) {
            cerr << "merge_states_per_preflop: output write failed\n";
            return 1;
        }

        cout << total_rows << '\n';
        return 0;
    }

    // Streaming merge (single-threaded read/write)
    optional<uint8_t> k_community;
    uint64_t total_rows = 0;

    ofstream out;
    streamoff n_community_pos = 0;
    streamoff count_pos = 0;

    constexpr size_t k_chunk_target = 1u << 20;
    vector<uint8_t> chunk;
    chunk.reserve(k_chunk_target);
    out.open(out_path, ios::binary);
    if (!out.good()) {
        cerr << "merge_states_per_preflop: cannot open for write: " << out_path.string() << '\n';
        return 1;
    }

    out.write(k_2pfc_magic.data(), static_cast<streamsize>(k_2pfc_magic.size()));
    out.put(static_cast<char>(static_cast<unsigned char>(2)));
    n_community_pos = out.tellp();
    out.put(static_cast<char>(0));

    count_pos = out.tellp();
    write_u64_le(out, 0);

    auto flush_chunk = [&]() {
        if (!chunk.empty()) {
            out.write(reinterpret_cast<const char*>(chunk.data()), static_cast<streamsize>(chunk.size()));
            chunk.clear();
        }
    };

    bool patched_n_community = false;

    for (size_t fi = 0; fi < n_files; ++fi) {
        const filesystem::path& fp = files[fi];
        const string stem = fp.stem().string();
        Hand hh1;
        Hand hh2;
        try {
            tie(hh1, hh2) = parseBoardsStem(stem);
        } catch (const exception& ex) {
            throw runtime_error(fp.string() + ": " + ex.what());
        }

        ifstream in(fp, ios::binary);
        if (!in.good()) {
            throw runtime_error("cannot open: " + fp.string());
        }

        readAndValidateHeader(in, fp, k_community);
        if (!patched_n_community) {
            out.seekp(n_community_pos);
            out.put(static_cast<char>(*k_community));
            out.seekp(0, ios::end);
            patched_n_community = true;
        }

        const uint64_t n = read_u64_le(in);
        const auto k = static_cast<size_t>(*k_community);

        vector<uint8_t> row(k);
        for (uint64_t r = 0; r < n; ++r) {
            if (k > 0) {
                in.read(reinterpret_cast<char*>(row.data()), static_cast<streamsize>(k));
                if (static_cast<size_t>(in.gcount()) != k) {
                    throw runtime_error("short read in " + fp.string());
                }
            }
            appendHuRecord(chunk, hh1, hh2, row.data(), k);
            ++total_rows;
            if (chunk.size() >= k_chunk_target) {
                flush_chunk();
            }
        }

        const size_t done = fi + 1;
        if (done % log_stride == 0 || done == n_files) {
            cerr << "[merge_states_per_preflop] progress " << done << '/' << n_files << " files, " << total_rows
                 << " rows\n";
        }
    }

    flush_chunk();
    out.seekp(count_pos);
    write_u64_le(out, total_rows);
    out.close();

    if (!out.good()) {
        cerr << "merge_states_per_preflop: output write failed\n";
        return 1;
    }

    cout << total_rows << '\n';
    return 0;

    } catch (const std::exception& ex) {
        cerr << "merge_states_per_preflop: " << ex.what() << '\n';
        return 1;
    }
}
