#include "AutoPullProbe.h"

#include <Arduino.h>
#include <Logging.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <new>

#include "network/HeadlessWifiJoin.h"
#include "network/WifiPowerSaveGuard.h"

namespace autopull {

namespace {
// TLS runs here, as it does on the 24 KB loop task (main.cpp SET_LOOP_TASK_STACK_SIZE).
constexpr uint32_t TASK_STACK_BYTES = 20 * 1024;
std::atomic<int> running{0};

struct ProbeArgs {
  std::shared_ptr<Probe>* ref;
  unsigned long budgetMs;
};

bool pollUntil(const std::function<bool()>& condition, const unsigned long timeoutMs) {
  const unsigned long start = millis();
  while (!condition()) {
    if (millis() - start >= timeoutMs) return false;
    delay(20);
  }
  return true;
}
}  // namespace

std::shared_ptr<Probe> Probe::start(const std::string& documentHash, const unsigned long budgetMs) {
  auto probe = std::make_shared<Probe>(documentHash);
  // The task owns one reference until it finishes, so leaving the book never frees it under the task.
  auto* const ref = new (std::nothrow) std::shared_ptr<Probe>(probe);
  if (!ref) return nullptr;
  auto* const args = new (std::nothrow) ProbeArgs{ref, budgetMs};
  if (!args) {
    delete ref;
    return nullptr;
  }
  running.fetch_add(1);
  if (xTaskCreate(&Probe::taskEntry, "autopull", TASK_STACK_BYTES, args, 1, nullptr) != pdPASS) {
    running.fetch_sub(1);
    delete args;
    delete ref;
    LOG_ERR("KOSync", "Auto pull probe: task not created (heap %u)", static_cast<unsigned>(ESP.getFreeHeap()));
    return nullptr;
  }
  return probe;
}

void Probe::taskEntry(void* arg) {
  auto* const args = static_cast<ProbeArgs*>(arg);
  std::shared_ptr<Probe>* const ref = args->ref;
  const unsigned long budgetMs = args->budgetMs;
  delete args;
  (*ref)->run(budgetMs);
  delete ref;
  running.fetch_sub(1);
  vTaskDelete(nullptr);
}

void Probe::run(const unsigned long budgetMs) {
  const unsigned long startedAt = millis();
  const unsigned long deadline = startedAt + budgetMs;
  const auto stop = [this] { return aborted.load(std::memory_order_acquire); };

  connected = headlesswifi::joinSavedNetwork("auto pull", budgetMs, stop);
  if (connected && !stop()) {
    WiFi.setSleep(false);
    WifiPowerSaveGuard psGuard;
    KOReaderRequestBounds bounds;
    bounds.deadlineMs = deadline;
    bounds.abort = stop;
    result = KOReaderSyncClient::getProgress(documentHash, remote, bounds);
  }
  LOG_INF("KOSync", "Auto pull probe: connected=%d result=%d remote=%.6f in %lu ms%s", connected,
          static_cast<int>(result), remote.percentage, millis() - startedAt, stop() ? " (aborted)" : "");
  finished.store(true, std::memory_order_release);
}

bool Probe::waitDone(const unsigned long timeoutMs) const {
  return pollUntil([this] { return done(); }, timeoutMs);
}

bool inFlight() { return running.load() > 0; }

bool waitIdle(const unsigned long timeoutMs) {
  return pollUntil([] { return !inFlight(); }, timeoutMs);
}

}  // namespace autopull
