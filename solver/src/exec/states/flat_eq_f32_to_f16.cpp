#include "solver/serialization/binary_utils.h"

#include <CLI/CLI.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include <stdfloat>

using namespace std;

namespace {

constexpr array<char, 8> k_flat_equity_magic{{'F', 'L', 'E', 'Q', 'T', 'B', 'L', '1'}};

}  // namespace

int main(int argc, char** argv) {
    string input_path;
    optional<string> output_path;

    CLI::App app{
        "Read FLEQTBL1 flat_equity_f32.bin (magic + u64 count + f32[]), write flat_equity_f16.bin "
        "(same header, f16 payload) next to the input unless --output is set"
    };
    app.add_option("input", input_path, "Path to flat_equity_f32.bin (FLEQTBL1 + f32 table)")->required();
    app.add_option(
        "-o,--output",
        output_path,
        "Output path (default: <input's directory>/flat_equity_f16.bin)"
    );

    CLI11_PARSE(app, argc, argv);

    const filesystem::path in_file{input_path};
    if (!filesystem::exists(in_file) || !filesystem::is_regular_file(in_file)) {
        cerr << "flat_eq_f32_to_f16: not a regular file: " << in_file << '\n';
        return 1;
    }

    filesystem::path out_file =
        output_path && !output_path->empty() ? filesystem::path{*output_path}
                                             : in_file.parent_path() / "flat_equity_f16.bin";

    ifstream in(in_file, ios::binary);
    if (!in) {
        cerr << "flat_eq_f32_to_f16: cannot open for read: " << in_file << '\n';
        return 1;
    }

    try {
        BinaryUtils::readExpectMagic8(
            in,
            k_flat_equity_magic,
            "flat_equity: bad magic (expected FLEQTBL1): " + in_file.string()
        );
        const uint64_t n = BinaryUtils::read<uint64_t>(in);
        if (!in) {
            throw runtime_error("flat_equity: short read (count): " + in_file.string());
        }
        if (n > numeric_limits<size_t>::max() / sizeof(float)) {
            throw runtime_error("flat_equity: count too large: " + in_file.string());
        }
        const size_t n_sz = static_cast<size_t>(n);
        vector<float> f32(n_sz);
        const streamsize nbytes = static_cast<streamsize>(n_sz * sizeof(float));
        in.read(reinterpret_cast<char*>(f32.data()), nbytes);
        if (!in || in.gcount() != nbytes) {
            throw runtime_error("flat_equity: short read (f32 payload): " + in_file.string());
        }
        BinaryUtils::ensureNoTrailingData(in, "flat_equity: trailing garbage or short payload: " + in_file.string());

        ofstream out(out_file, ios::binary);
        if (!out) {
            throw runtime_error("cannot open for write: " + out_file.string());
        }
        BinaryUtils::writeMagic8(out, k_flat_equity_magic);
        BinaryUtils::write<uint64_t>(out, n);
        for (size_t i = 0; i < n_sz; ++i) {
            const _Float16 h = static_cast<_Float16>(f32[i]);
            out.write(reinterpret_cast<char const*>(&h), sizeof(_Float16));
        }
        out.close();
        if (!out) {
            throw runtime_error("write failed: " + out_file.string());
        }

        cerr << "flat_eq_f32_to_f16: wrote " << out_file << " (" << n << " x f16)\n";
    } catch (const exception& e) {
        cerr << "flat_eq_f32_to_f16: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
