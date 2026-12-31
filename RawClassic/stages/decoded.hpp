#pragma once
#include "stage16.hpp"
#include <filesystem>
#include <fstream>
#include <json-c/json.h>
#include <memory>
#include <openssl/sha.h>
#include <vector>
namespace rc16 {
struct Decoded {
  std::vector<U> first, curve, last;
  Decoded(const std::filesystem::path &dir, bool nc, const std::string &dr) {
    using J = json_object;
    std::unique_ptr<J, decltype(&json_object_put)> manifest(
        json_object_from_file((dir / "manifest.json").c_str()),
        json_object_put);
    auto get = [](J *j, const char *key) {
      return json_object_object_get(j, key);
    };
    auto files = get(manifest.get(), "files");
    if (!json_object_is_type(files, json_type_array))
      throw std::runtime_error("invalid table manifest");
    auto read = [&](std::string suffix, unsigned intervals,
                    bool shared = false) {
      auto file =
          std::string(nc ? "FujiXT3-CN_" : "FujiXT3-CC_") + suffix + ".u16";
      J *row = nullptr;
      auto str = [&](J *j, const char *k) {
        auto s = json_object_get_string(get(j, k));
        return std::string(s ? s : "");
      };
      for (size_t i = 0; i < json_object_array_length(files); ++i) {
        auto entry = json_object_array_get_idx(files, i);
        if (str(entry, "output") == file) {
          if (row)
            throw std::runtime_error("duplicate " + file);
          row = entry;
        }
      }
      size_t n = intervals + 1, count = shared ? n : 3 * n * n * n;
      auto dims = get(row, "dimensions");
      bool valid = row && str(row, "format") == "uint16-le" &&
                   str(row, "type") == (shared ? "curve" : "3d-lut") &&
                   json_object_get_uint64(get(row, "value_count")) == count &&
                   json_object_is_type(dims, json_type_array) &&
                   json_object_array_length(dims) == 3;
      for (int c = 0; valid && c < 3; ++c)
        valid = json_object_get_uint64(json_object_array_get_idx(dims, c)) ==
                intervals;
      if (shared)
        valid = valid && json_object_get_boolean(get(row, "shared")) &&
                json_object_get_int(get(row, "curve_count")) == 1 &&
                json_object_get_int(get(row, "applies_to_channels")) == 3;
      if (!valid)
        throw std::runtime_error("missing or incompatible " + file);
      std::ifstream in(dir / file, std::ios::binary);
      std::vector<unsigned char> bytes(count * 2);
      if (!in.read(reinterpret_cast<char *>(bytes.data()), bytes.size()) ||
          in.peek() != EOF)
        throw std::runtime_error("invalid size " + file);
      unsigned char digest[32];
      SHA256(bytes.data(), bytes.size(), digest);
      std::string hex;
      for (unsigned char v : digest) {
        hex += "0123456789abcdef"[v >> 4];
        hex += "0123456789abcdef"[v & 15];
      }
      if (hex != str(row, "decoded_sha256"))
        throw std::runtime_error("checksum mismatch " + file);
      std::vector<U> data(count);
      for (size_t i = 0; i < count; i++)
        data[i] = bytes[2 * i] | unsigned(bytes[2 * i + 1]) << 8;
      if (shared && !std::is_sorted(data.begin(), data.end()))
        throw std::runtime_error("non-monotone " + file);
      return data;
    };
    first = read("ST1", 32);
    curve = read("ST2_D" + dr, 16383, true);
    last = read("ST3_D" + dr, 16);
  }
  Pipeline view() const {
    return {{32, first}, {{curve, curve, curve}}, {16, last}};
  }
};
} // namespace rc16
