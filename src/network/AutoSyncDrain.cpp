#include "AutoSyncDrain.h"

#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFi.h>

#include <algorithm>
#include <string>

#include "AutoSyncPolicy.h"
#include "KOReaderCredentialStore.h"
#include "KOReaderSyncClient.h"
#include "WifiCredentialStore.h"
#include "activities/RenderLock.h"
#include "activities/reader/KOReaderSyncActivity.h"
#include "network/AutoPullProbe.h"
#include "network/HeadlessWifiJoin.h"
#include "network/WifiPowerSaveGuard.h"

namespace autosyncdrain {

namespace {
// The list is tiny (MAX_PENDING_BOOKS lines); this only refuses a corrupt file.
constexpr size_t PENDING_FILE_CAP = 32 * 1024;
// Same floor as the sleep-time plugin join in main.cpp.
constexpr uint16_t MIN_BATTERY_PERCENT = 20;

std::vector<koautosync::PendingBook> loadList() {
  std::string text;
  if (!Storage.exists(PENDING_FILE)) return {};
  if (!Storage.readFileToString("KOSync", PENDING_FILE, PENDING_FILE_CAP, text)) return {};
  return koautosync::parsePending(text);
}

void saveList(const std::vector<koautosync::PendingBook>& list) {
  if (list.empty()) {
    if (Storage.exists(PENDING_FILE)) Storage.remove(PENDING_FILE);
    return;
  }
  Storage.ensureDirectoryExists("/.crosspoint");
  if (!Storage.writeFile(PENDING_FILE, String(koautosync::serializePending(list).c_str()))) {
    LOG_ERR("KOSync", "Could not write the pending sync list");
  }
}

koautosync::PushOutcome pushOne(const koautosync::PendingBook& book, const KOReaderRequestBounds& bounds) {
  KOReaderProgress remote{};
  const auto getResult = KOReaderSyncClient::getProgress(book.document, remote, bounds);
  if (getResult != KOReaderSyncClient::OK && getResult != KOReaderSyncClient::NOT_FOUND) {
    LOG_ERR("KOSync", "Sleep push %s: fetch failed: %s (http=%d)", book.path.c_str(),
            KOReaderSyncClient::errorString(getResult), KOReaderSyncClient::lastHttpCode);
    return koautosync::PushOutcome::Failed;
  }
  const bool remoteFound = getResult == KOReaderSyncClient::OK;
  if (!koautosync::shouldPushPending(book, remoteFound, remote.progress, remote.percentage)) {
    LOG_INF("KOSync", "Sleep push %s: skipped, server not behind (local=%.6f remote=%.6f)", book.path.c_str(),
            book.percentage, remote.percentage);
    return koautosync::PushOutcome::Skipped;
  }

  CrossPointPosition position{};
  position.spineIndex = book.spineIndex;
  position.pageNumber = book.pageNumber;
  position.totalPages = book.totalPages;
  if (book.paragraphIndex > 0) {
    position.paragraphIndex = book.paragraphIndex;
    position.hasParagraphIndex = true;
  }
  const SavedProgressPosition koPos{book.xpath, book.percentage};
  // The book is closed: metadata comes from what was saved when it was left.
  KOReaderProgress progress =
      KOReaderSyncActivity::buildUploadProgress(book.document, koPos, position, book.path, nullptr);
  if (progress.metadata) {
    progress.metadata->title = book.title;
    progress.metadata->authors = book.author;
  }
  KOReaderSyncClient::Error putResult;
  {
    WifiPowerSaveGuard psGuard;
    putResult = KOReaderSyncClient::updateProgress(progress, bounds);
  }
  if (putResult != KOReaderSyncClient::OK) {
    LOG_ERR("KOSync", "Sleep push %s: upload failed: %s (http=%d)", book.path.c_str(),
            KOReaderSyncClient::errorString(putResult), KOReaderSyncClient::lastHttpCode);
    return koautosync::PushOutcome::Failed;
  }
  LOG_INF("KOSync", "Sleep push %s: uploaded %.6f %s", book.path.c_str(), book.percentage, book.xpath.c_str());
  return koautosync::PushOutcome::Pushed;
}
}  // namespace

void recordPending(const koautosync::PendingBook& book) {
  auto list = loadList();
  koautosync::upsertPending(list, book);
  saveList(list);
  LOG_INF("KOSync", "Pending sync: %s at %.6f (%u waiting)", book.path.c_str(), book.percentage,
          static_cast<unsigned>(list.size()));
}

bool autoSyncAllowed() {
  if (!koautosync::enabled(KOREADER_STORE.getAutoSync(), KOREADER_STORE.hasCredentials())) return false;
  if (powerManager.getBatteryPercentage() < MIN_BATTERY_PERCENT) {
    LOG_INF("KOSync", "Auto sync skipped: battery low");
    return false;
  }
  WIFI_STORE.loadFromFile();
  if (WIFI_STORE.getCredentialCount() == 0) {
    LOG_INF("KOSync", "Auto sync skipped: no saved WiFi network");
    return false;
  }
  return true;
}

void drainOnSleep() {
  const unsigned long startedAt = millis();
  const unsigned long deadline = startedAt + DRAIN_BUDGET_MS;
  const auto msLeft = [deadline] {
    const long left = static_cast<long>(deadline - millis());
    return left > 0 ? static_cast<unsigned long>(left) : 0UL;
  };

  std::vector<koautosync::PendingBook> list;
  bool allowed = false;
  {
    RenderLock lock;
    list = loadList();
    allowed = !list.empty() && autoSyncAllowed();
  }
  if (!allowed) return;

  LOG_INF("KOSync", "Sleep drain: %u book(s) to push (heap %u)", static_cast<unsigned>(list.size()),
          static_cast<unsigned>(ESP.getFreeHeap()));
  // An open-time probe still winding down owns the radio until it finishes.
  if (autopull::inFlight() && !autopull::waitIdle(msLeft())) {
    LOG_INF("KOSync", "Sleep drain: auto pull probe still running; books wait for next sleep");
    return;
  }
  const bool wasConnected = WiFi.status() == WL_CONNECTED;
  const unsigned long joinBudget = std::min(msLeft(), headlesswifi::AUTO_JOIN_TIMEOUT_MS);
  if (!wasConnected && !headlesswifi::joinSavedNetwork("sleep drain", joinBudget)) {
    LOG_INF("KOSync", "Sleep drain: saved network did not connect; %u book(s) wait for next sleep",
            static_cast<unsigned>(list.size()));
  } else {
    WiFi.setSleep(false);
    KOReaderRequestBounds bounds;
    bounds.deadlineMs = deadline;
    const auto result = koautosync::drainPending(
        list, [&msLeft] { return msLeft() == 0; },
        [&bounds](const koautosync::PendingBook& book) { return pushOne(book, bounds); });
    LOG_INF("KOSync", "Sleep drain: pushed %u, skipped %u, failed %u, not reached %u in %lu ms",
            static_cast<unsigned>(result.pushed), static_cast<unsigned>(result.skipped),
            static_cast<unsigned>(result.failed), static_cast<unsigned>(result.notReached), millis() - startedAt);
    RenderLock lock;
    saveList(list);
  }

  if (!wasConnected && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
}

}  // namespace autosyncdrain
