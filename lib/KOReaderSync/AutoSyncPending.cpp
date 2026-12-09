#include "AutoSyncPending.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "AutoSyncPolicy.h"

namespace koautosync {

namespace {
constexpr size_t FIELD_COUNT = 10;

std::string escapeField(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  for (const char c : in) {
    if (c == '\\') {
      out += "\\\\";
    } else if (c == '\t') {
      out += "\\t";
    } else if (c == '\n') {
      out += "\\n";
    } else {
      out += c;
    }
  }
  return out;
}

std::vector<std::string> splitFields(const std::string& line) {
  std::vector<std::string> fields(1);
  for (size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (c == '\t') {
      fields.emplace_back();
    } else if (c == '\\' && i + 1 < line.size()) {
      const char next = line[++i];
      fields.back() += next == 't' ? '\t' : next == 'n' ? '\n' : next;
    } else {
      fields.back() += c;
    }
  }
  return fields;
}

bool parseInt(const std::string& s, long& out) {
  if (s.empty()) return false;
  char* end = nullptr;
  out = std::strtol(s.c_str(), &end, 10);
  return end && *end == '\0';
}

bool parseFloat(const std::string& s, float& out) {
  if (s.empty()) return false;
  char* end = nullptr;
  out = std::strtof(s.c_str(), &end);
  return end && *end == '\0' && std::isfinite(out);
}

CrossPointPosition positionFromXPath(const std::string& xpath) {
  CrossPointPosition pos{};
  const int spine = spineFromXPath(xpath);
  if (spine >= 0) {
    pos.spineIndex = spine;
    pos.hasResolvedSpineIndex = true;
  }
  return pos;
}
}  // namespace

void upsertPending(std::vector<PendingBook>& list, PendingBook book, const size_t maxEntries) {
  for (auto it = list.begin(); it != list.end(); ++it) {
    if (it->path == book.path) {
      list.erase(it);
      break;
    }
  }
  list.push_back(std::move(book));
  while (list.size() > maxEntries) list.erase(list.begin());
}

std::string serializePending(const std::vector<PendingBook>& list) {
  std::string out;
  for (const auto& b : list) {
    out += escapeField(b.path) + '\t' + escapeField(b.document) + '\t' + escapeField(b.xpath) + '\t';
    char number[24];
    snprintf(number, sizeof(number), "%.6f", static_cast<double>(b.percentage));
    out += number;
    out += '\t' + std::to_string(b.spineIndex) + '\t' + std::to_string(b.pageNumber) + '\t' +
           std::to_string(b.totalPages) + '\t' + std::to_string(b.paragraphIndex) + '\t' + escapeField(b.title) +
           '\t' + escapeField(b.author) + '\n';
  }
  return out;
}

std::vector<PendingBook> parsePending(const std::string& text) {
  std::vector<PendingBook> list;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(start, end - start);
    start = end + 1;
    const auto f = splitFields(line);
    if (f.size() != FIELD_COUNT || f[0].empty() || f[1].empty()) continue;
    PendingBook b;
    long spine = 0;
    long page = 0;
    long total = 0;
    long para = 0;
    if (!parseFloat(f[3], b.percentage) || !parseInt(f[4], spine) || !parseInt(f[5], page) ||
        !parseInt(f[6], total) || !parseInt(f[7], para) || para < 0 || para > UINT16_MAX) {
      continue;
    }
    b.path = f[0];
    b.document = f[1];
    b.xpath = f[2];
    b.spineIndex = static_cast<int>(spine);
    b.pageNumber = static_cast<int>(page);
    b.totalPages = static_cast<int>(total);
    b.paragraphIndex = static_cast<uint16_t>(para);
    b.title = f[8];
    b.author = f[9];
    list.push_back(std::move(b));
  }
  return list;
}

int spineFromXPath(const std::string& xpath) {
  static const std::string key = "DocFragment[";
  const size_t at = xpath.find(key);
  if (at == std::string::npos) return -1;
  const size_t digits = at + key.size();
  const size_t close = xpath.find(']', digits);
  if (close == std::string::npos || close == digits) return -1;
  long n = 0;
  if (!parseInt(xpath.substr(digits, close - digits), n) || n < 1) return -1;
  return static_cast<int>(n - 1);
}

ProgressComparison compareKoPositions(const std::string& localXPath, const float localPercentage,
                                      const std::string& remoteXPath, const float remotePercentage) {
  if (!localXPath.empty() && localXPath == remoteXPath) return ProgressComparison::Synchronized;
  return compareProgress(positionFromXPath(localXPath), localPercentage, positionFromXPath(remoteXPath),
                         remotePercentage);
}

bool shouldPushPending(const PendingBook& local, const bool remoteFound, const std::string& remoteXPath,
                       const float remotePercentage) {
  if (!remoteFound) return shouldPush(false, ProgressComparison::Unknown);
  return shouldPush(true, compareKoPositions(local.xpath, local.percentage, remoteXPath, remotePercentage));
}

bool probeFoundRemoteAhead(const std::string& localXPath, const float localPercentage, const bool remoteFound,
                           const std::string& remoteXPath, const float remotePercentage) {
  if (!remoteFound) return false;
  return shouldPull(compareKoPositions(localXPath, localPercentage, remoteXPath, remotePercentage));
}

DrainResult drainPending(std::vector<PendingBook>& list, const std::function<bool()>& expired,
                         const std::function<PushOutcome(const PendingBook&)>& push) {
  DrainResult result;
  size_t i = 0;
  while (i < list.size()) {
    if (expired()) {
      result.notReached = list.size() - i;
      break;
    }
    switch (push(list[i])) {
      case PushOutcome::Pushed:
        ++result.pushed;
        list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
        break;
      case PushOutcome::Skipped:
        ++result.skipped;
        list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
        break;
      case PushOutcome::Failed:
        ++result.failed;
        ++i;
        break;
    }
  }
  return result;
}

}  // namespace koautosync
