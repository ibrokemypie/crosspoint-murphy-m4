#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "ProgressComparison.h"

// Books whose progress still has to reach the sync server. Leaving a book
// records it here without touching the network; the next sleep joins Wi-Fi
// once and pushes every entry (autosync-pending on the SD card). Kept free of
// Arduino so native tests can run it.
namespace koautosync {

// A book's KOSync position, computed while it was still open in the reader:
// the XPath needs the book's section layout, so it cannot be worked out later
// from the saved spine and page alone.
struct PendingBook {
  std::string path;
  std::string document;  // KOSync document hash
  std::string xpath;
  float percentage = 0.0f;  // 0..1
  int spineIndex = 0;
  int pageNumber = 0;
  int totalPages = 0;
  uint16_t paragraphIndex = 0;  // 0 = none
  std::string title;
  std::string author;
};

// Oldest entries are dropped past this many, so the file stays small.
constexpr size_t MAX_PENDING_BOOKS = 32;

// Adds or replaces (by path) a book, most recent last.
void upsertPending(std::vector<PendingBook>& list, PendingBook book, size_t maxEntries = MAX_PENDING_BOOKS);

// One line per book, tab-separated, with \t, \n and \\ escaped.
std::string serializePending(const std::vector<PendingBook>& list);
// Lines that do not parse are dropped.
std::vector<PendingBook> parsePending(const std::string& text);

// The spine index a KOReader XPath names (/body/DocFragment[N] is spine N-1),
// or -1 when it names none.
int spineFromXPath(const std::string& xpath);

// Compares two KOSync positions without the book open: the same XPath is the
// same place (devices compute its percentage differently), else chapters
// from the XPaths, then the percentages.
ProgressComparison compareKoPositions(const std::string& localXPath, float localPercentage,
                                      const std::string& remoteXPath, float remotePercentage);

// Newer-only push decision for a book that is no longer open
// (compareKoPositions). Pushes when the server has no record or this device
// is ahead.
bool shouldPushPending(const PendingBook& local, bool remoteFound, const std::string& remoteXPath,
                       float remotePercentage);

// Whether the open-time probe should hand over to the visible pull: only when
// the server has a record and it is ahead of this device (compareKoPositions).
bool probeFoundRemoteAhead(const std::string& localXPath, float localPercentage, bool remoteFound,
                           const std::string& remoteXPath, float remotePercentage);

enum class PushOutcome : uint8_t { Pushed, Skipped, Failed };

struct DrainResult {
  size_t pushed = 0;
  size_t skipped = 0;
  size_t failed = 0;
  size_t notReached = 0;
};

// Pushes each entry in order until `expired()` says the drain's deadline has
// passed. Pushed and skipped entries are removed; failed ones and those not
// reached stay for the next sleep.
DrainResult drainPending(std::vector<PendingBook>& list, const std::function<bool()>& expired,
                         const std::function<PushOutcome(const PendingBook&)>& push);

}  // namespace koautosync
