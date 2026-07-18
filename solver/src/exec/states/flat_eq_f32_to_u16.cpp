#include "solver/serialization/binary_utils.h"

#include <CLI/CLI.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

namespace {

constexpr array<char, 8> k_flat_equity_magic{{'F', 'L', 'E', 'Q', 'T', 'B', 'L', '1'}};

/** Map float `f` to u16 so `u / UINT16_MAX` is as close as possible to `f` (equities in [0, 1]). */
uint16_t float32_to_ratio_u16(float f) {
    constexpr double k_max = static_cast<double>(numeric_limits<uint16_t>::max());
    if (f < 0.0F || f > 1.0F) {
        throw runtime_error("float32_to_ratio_u16: f out of range [0, 1]: " + to_string(f));
    }
    const double scaled = static_cast<double>(f) * k_max;
    return static_cast<uint16_t>(llround(scaled));
}

}  // namespace

int main(int argc, char** argv) {
    string input_path;
    optional<string> output_path;

    CLI::App app{
        "Read FLEQTBL1 flat_equity_f32.bin (magic + u64 count + f32[]), write flat_equity_u16.bin "
        "(same header, u16 payload: u/65535 ~ f) next to the input unless --output is set"
    };
    app.add_option("input", input_path, "Path to flat_equity_f32.bin (FLEQTBL1 + f32 table)")->required();
    app.add_option(
        "-o,--output",
        output_path,
        "Output path (default: <input's directory>/flat_equity_u16.bin)"
    );

    CLI11_PARSE(app, argc, argv);

    const filesystem::path in_file{input_path};
    if (!filesystem::exists(in_file) || !filesystem::is_regular_file(in_file)) {
        cerr << "flat_eq_f32_to_u16: not a regular file: " << in_file << '\n';
        return 1;
    }

    filesystem::path out_file =
        output_path && !output_path->empty() ? filesystem::path{*output_path}
                                             : in_file.parent_path() / "flat_equity_u16.bin";

    ifstream in(in_file, ios::binary);
    if (!in) {
        cerr << "flat_eq_f32_to_u16: cannot open for read: " << in_file << '\n';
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

        if (n_sz > numeric_limits<size_t>::max() / sizeof(uint16_t)) {
            throw runtime_error("flat_equity: count too large for u16 output: " + in_file.string());
        }

        ofstream out(out_file, ios::binary);
        if (!out) {
            throw runtime_error("cannot open for write: " + out_file.string());
        }
        BinaryUtils::writeMagic8(out, k_flat_equity_magic);
        BinaryUtils::write<uint64_t>(out, n);
        for (size_t i = 0; i < n_sz; ++i) {
            const uint16_t u = float32_to_ratio_u16(f32[i]);
            out.write(reinterpret_cast<char const*>(&u), sizeof(uint16_t));
        }
        out.close();
        if (!out) {
            throw runtime_error("write failed: " + out_file.string());
        }

        cerr << "flat_eq_f32_to_u16: wrote " << out_file << " (" << n << " x u16)\n";
    } catch (const exception& e) {
        cerr << "flat_eq_f32_to_u16: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
