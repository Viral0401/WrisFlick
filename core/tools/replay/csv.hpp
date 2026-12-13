// Minimal readers for the trace and expected-output formats
// (docs/trace-format.md). Strict: any deviation is an error, so a malformed
// test file fails loudly instead of silently replaying less.
#pragma once

#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace wfreplay {

using Metadata = std::vector<std::pair<std::string, std::string>>;

struct Row {
  int line = 0;
  std::vector<std::string> f;  // all fields, f[0] = t_ns
  long long t() const { return std::stoll(f[0]); }
};

inline std::vector<std::string> split(const std::string& line) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : line) {
    if (c == ',') {
      out.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  out.push_back(cur);
  return out;
}

// Reads a file with the given version line and column header; returns the
// data rows, each with exactly `fields` fields. "# key=value" lines before
// the header go to `meta` if given.
inline std::vector<Row> read_csv(const std::string& path, const std::string& version_line,
                                 const std::string& columns, size_t fields,
                                 Metadata* meta = nullptr) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open " + path);
  std::string line;
  if (!std::getline(in, line) || line != version_line) {
    throw std::runtime_error(path + ": first line must be '" + version_line + "'");
  }
  std::vector<Row> rows;
  bool header = false;
  int n = 1;
  while (std::getline(in, line)) {
    ++n;
    if (!line.empty() && line[0] == '#') {
      const size_t eq = line.find('=');
      if (meta != nullptr && !header && line.rfind("# ", 0) == 0 && eq != std::string::npos) {
        meta->emplace_back(line.substr(2, eq - 2), line.substr(eq + 1));
      }
      continue;
    }
    if (!header) {
      if (line != columns) throw std::runtime_error(path + ":" + std::to_string(n) + ": bad column header");
      header = true;
      continue;
    }
    Row r{n, split(line)};
    if (r.f.size() != fields) {
      throw std::runtime_error(path + ":" + std::to_string(n) + ": expected " + std::to_string(fields) +
                               " fields, got " + std::to_string(r.f.size()));
    }
    rows.push_back(std::move(r));
  }
  if (!header) throw std::runtime_error(path + ": missing column header");
  return rows;
}

inline std::vector<Row> read_trace(const std::string& path, Metadata* meta = nullptr) {
  return read_csv(path, "# wrisflick-trace v1", "t_ns,kind,v0,v1,v2,v3,v4,v5", 8, meta);
}

inline std::vector<Row> read_expected(const std::string& path) {
  return read_csv(path, "# wrisflick-expected v1", "t_ns,event,a0,a1,a2,a3", 6);
}

}  // namespace wfreplay
