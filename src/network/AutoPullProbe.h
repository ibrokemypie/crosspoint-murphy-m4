#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "KOReaderSyncClient.h"

// The open-time auto pull's network half, off the loop task: a FreeRTOS task
// joins the saved network and fetches the book's server position while the
// reader keeps taking input and turning pages. The reader polls done() and
// decides on the loop task whether the visible pull is needed at all. The task
// never draws, takes no RenderLock, reads no SD card and never turns the radio
// off: the loop task does that once it has read the result.
namespace autopull {

// One deadline over the probe: the join and the fetch.
constexpr unsigned long PROBE_BUDGET_MS = 12000;

class Probe {
 public:
  // Starts the task for this document hash. Null when the task could not be
  // created (the caller falls back to the visible pull).
  static std::shared_ptr<Probe> start(const std::string& documentHash, unsigned long budgetMs = PROBE_BUDGET_MS);

  bool done() const { return finished.load(std::memory_order_acquire); }
  // Asks the task to stop: the join stops within 100 ms, a request at its next poll.
  void abort() { aborted.store(true, std::memory_order_release); }
  // Waits up to timeoutMs for the task to finish. True when it has.
  bool waitDone(unsigned long timeoutMs) const;

  // Valid once done().
  bool connected = false;
  KOReaderSyncClient::Error result = KOReaderSyncClient::NETWORK_ERROR;
  KOReaderProgress remote{};

  explicit Probe(std::string hash) : documentHash(std::move(hash)) {}

 private:
  static void taskEntry(void* arg);
  void run(unsigned long budgetMs);

  std::string documentHash;
  std::atomic<bool> finished{false};
  std::atomic<bool> aborted{false};
};

// Whether any probe task is still running (the sleep drain waits for it).
bool inFlight();
// Waits up to timeoutMs for every probe task to finish. True when none runs.
bool waitIdle(unsigned long timeoutMs);

}  // namespace autopull
