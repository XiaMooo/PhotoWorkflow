#pragma once
#include "common.hpp"
struct Bridge {
  Child child;
  string buffer;
  int id = 0;
  J rpc(string method, J params) {
    child.send(J{{"jsonrpc", "2.0"},
                 {"method", method},
                 {"id", ++id},
                 {"params", params}}
                   .dump() +
               "\n");
    alarm(300);
    for (;;) {
      size_t end = buffer.find('\n');
      while (end == string::npos) {
        char block[65536];
        auto n = read(child.out, block, sizeof block);
        if (n < 0 && errno == EINTR)
          continue;
        check(n > 0, "MCP disconnected");
        auto start = buffer.size();
        buffer.append(block, n);
        end = buffer.find('\n', start);
      }
      J r = J::parse(buffer.substr(0, end));
      buffer.erase(0, end + 1);
      if (r["id"] != id)
        continue;
      alarm(0);
      if (r.contains("error"))
        throw runtime_error(r["error"].dump().substr(0, 600));
      return r.at("result");
    }
  }
  Bridge(Args cmd, bool lc) : child(cmd) {
    rpc("initialize",
        {{"protocolVersion", lc ? "2025-06-18" : "2025-03-26"},
         {"capabilities", J::object()},
         {"clientInfo", {{"name", "PhotoMasks"}, {"version", "2"}}}});
    child.send(
        J{{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}}.dump() +
        "\n");
    if (lc)
      rpc("tools/list", J::object());
  }
  J operator()(string tool, J args = J::object(), fs::path image = {}) {
    auto r = rpc("tools/call", {{"name", tool}, {"arguments", args}});
    if (r.value("isError", false))
      throw runtime_error(r.dump().substr(0, 600));
    if (!image.empty()) {
      bool saved = false;
      for (auto &item : r.at("content")) {
        if (item.at("type") != "image")
          continue;
        string data = item.at("data");
        check(!data.empty() && data.size() % 4 == 0 && data.size() < INT_MAX,
              "Invalid MCP image");
        vector<unsigned char> bytes(data.size());
        int n = EVP_DecodeBlock(
            bytes.data(), reinterpret_cast<const unsigned char *>(data.data()),
            data.size());
        check(n > 2 && !fs::exists(image), "Invalid image or existing preview");
        ofstream file(image, ios::binary);
        file.exceptions(ios::badbit | ios::failbit);
        file.write(reinterpret_cast<const char *>(bytes.data()),
                   n - data.ends_with("=") - data.ends_with("=="));
        file.close();
        saved = true;
        break;
      }
      check(saved, "Missing MCP image");
    }
    for (auto &item : r.at("content"))
      if (item.at("type") == "text") {
        string text = item.at("text");
        J x = J::parse(text, nullptr, false);
        if (x.is_discarded())
          return text;
        if (x.is_object() && ((x.contains("error") && x["error"] != false &&
                               !x["error"].empty()) ||
                              x.value("ok", true) == false ||
                              (x.contains("refused") && x["refused"] != false &&
                               !x["refused"].empty())))
          throw runtime_error(text.substr(0, 600));
        return x;
      }
    return J::object();
  }
};
