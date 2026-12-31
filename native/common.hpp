#pragma once
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <openssl/evp.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
using namespace std;
namespace fs = std::filesystem;
using J = nlohmann::json;
using Args = vector<string>;
fs::path homeDir = fs::canonical("/proc/self/exe").parent_path();
void check(bool b, string msg) {
  if (!b)
    throw runtime_error(msg);
}
double number(string s) {
  size_t n;
  double v = stod(s, &n);
  check(n == s.size() && isfinite(v), "Invalid number: " + s);
  return v;
}
int integer(string s) {
  double v = number(s);
  check(v >= INT_MIN && v <= INT_MAX && floor(v) == v, "Expected integer");
  return int(v);
}
void fresh(fs::path d) {
  check(fs::create_directories(d), "Choose a new directory: " + d.string());
}
J loadJson(fs::path f) {
  ifstream s(f);
  check(bool(s), f.string());
  return J::parse(s);
}
void saveJson(fs::path f, const J &j) {
  ofstream s;
  s.exceptions(ios::failbit | ios::badbit);
  s.open(f);
  s << j.dump(2) << endl;
  s.close();
}
string sha(fs::path f) {
  ifstream s(f, ios::binary);
  check(bool(s), f.string());
  unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> c(EVP_MD_CTX_new(),
                                                       EVP_MD_CTX_free);
  check(c && EVP_DigestInit_ex(c.get(), EVP_sha256(), nullptr), "SHA init");
  char b[65536];
  while (s.read(b, sizeof b) || s.gcount())
    check(EVP_DigestUpdate(c.get(), b, s.gcount()), "SHA read");
  unsigned char out[32];
  check(s.eof() && EVP_DigestFinal_ex(c.get(), out, nullptr), f.string());
  ostringstream t;
  for (auto v : out)
    t << hex << setw(2) << setfill('0') << int(v);
  return t.str();
}
struct Child {
  pid_t pid;
  int in, out;
  Child(Args cmd) {
    int a[2], b[2];
    check(!pipe2(a, O_CLOEXEC) && !pipe2(b, O_CLOEXEC), "pipe");
    posix_spawn_file_actions_t act;
    posix_spawn_file_actions_init(&act);
    posix_spawn_file_actions_adddup2(&act, a[0], 0);
    posix_spawn_file_actions_adddup2(&act, b[1], 1);
    vector<char *> argv;
    for (auto &x : cmd)
      argv.push_back(x.data());
    argv.push_back(nullptr);
    int rc = posix_spawnp(&pid, argv[0], &act, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&act);
    close(a[0]);
    close(b[1]);
    in = a[1];
    out = b[0];
    check(!rc, cmd[0] + ": " + strerror(rc));
  }
  void send(string s) {
    size_t n = 0;
    while (n < s.size()) {
      auto r = write(in, s.data() + n, s.size() - n);
      if (r < 0 && errno == EINTR)
        continue;
      check(r > 0, "pipe closed");
      n += r;
    }
  }
  int finish() {
    if (in >= 0)
      close(exchange(in, -1));
    if (out >= 0)
      close(exchange(out, -1));
    int st;
    while (waitpid(pid, &st, 0) < 0)
      if (errno != EINTR)
        return -1;
    pid = -1;
    return st;
  }
  ~Child() {
    if (pid > 0)
      finish();
  }
};
string run(Args cmd) {
  Child p(cmd);
  close(exchange(p.in, -1));
  string s;
  char b[8192];
  for (;;) {
    auto n = read(p.out, b, sizeof b);
    if (n < 0 && errno == EINTR)
      continue;
    check(n >= 0, "pipe");
    if (!n)
      break;
    s.append(b, n);
  }
  check(p.finish() == 0, cmd.front() + " failed");
  return s;
}
