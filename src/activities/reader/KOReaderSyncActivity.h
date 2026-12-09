#pragma once
#include <Epub.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include "KOReaderSyncClient.h"
#include "ProgressMapper.h"
#include "activities/Activity.h"
#include "components/UiAppHost.h"

/**
 * Activity for syncing reading progress with KOReader sync server.
 *
 * Flow:
 * 1. Connect to WiFi (if not connected)
 * 2. Calculate document hash
 * 3. Fetch remote progress
 * 4. Show comparison and options (Apply/Upload)
 * 5. Apply or upload progress
 *
 * Mode::AutoPull follows the same flow without the picker or any prompt (see Mode).
 */
class KOReaderSyncActivity final : public Activity, private UiAppHost {
 public:
  enum class Mode : uint8_t {
    Manual,
    // Joins WiFi only to flush plugged-outbox events; needs no sync server.
    PluginEventsOnly,
    // Auto sync on book open: saved networks only, never uploads, jumps to a
    // remote position ahead of local without asking, and returns to the reader
    // silently on every other outcome.
    AutoPull,
  };

  explicit KOReaderSyncActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& epubPath,
                                CrossPointPosition localPosition, SavedProgressPosition localKoPos,
                                std::string localChapterName, Mode mode = Mode::Manual);

  // The body of a progress upload: percentage, KOReader XPath, the rich position
  // where the server supports it, and metadata when enabled. Manual upload and
  // the auto push both send this. epub may be null (metadata then has the filename only).
  static KOReaderProgress buildUploadProgress(const std::string& documentHash, const SavedProgressPosition& koPos,
                                              const CrossPointPosition& position, const std::string& epubPath,
                                              Epub* epub);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state == CONNECTING || state == SYNCING || state == UPLOADING; }

 private:
  enum State {
    WIFI_SELECTION,
    CONNECTING,
    SYNCING,
    SHOWING_RESULT,
    UPLOADING,
    UPLOAD_COMPLETE,
    SYNC_COMPLETE,
    NO_REMOTE_PROGRESS,
    SYNC_FAILED,
    NO_CREDENTIALS
  };

  std::shared_ptr<Epub> epub;  // null until lazy-loaded after TLS in performSync()
  std::string epubPath;
  std::string localChapterName;
  CrossPointPosition localPosition;

  State state = WIFI_SELECTION;
  std::string statusMessage;
  std::string documentHash;

  // Remote progress data
  bool hasRemoteProgress = false;
  KOReaderProgress remoteProgress;
  CrossPointPosition remotePosition;

  // Local progress as KOReader format (pre-computed before Epub was released)
  SavedProgressPosition localProgress;

  // Selection in result screen (0=Apply, 1=Upload)
  int selectedOption = 0;

  // Timed return for successful smart-sync terminal states.
  unsigned long autoReturnAt = 0;
  static constexpr unsigned long AUTO_RETURN_DELAY_MS = 1200;

  // Tracks whether this session activated WiFi. Set in onEnter past the credentials
  // check; checked in onExit to decide whether to silent-reboot. Can't rely on
  // WiFi.getMode() because performUpload() calls esp_wifi_stop() on the way out,
  // which makes WiFi.getMode() return WIFI_MODE_NULL.
  bool wifiActivated = false;
  // Set once a remote position was saved; only then does an auto pull reboot into the reader.
  bool positionApplied = false;

  const Mode mode;
  // The auto pull's one deadline over the join and its fetches (millis()).
  static constexpr unsigned long AUTO_PULL_BUDGET_MS = 20000;
  static constexpr unsigned long AUTO_PULL_JOIN_MS = 15000;
  unsigned long autoPullDeadline = 0;

  void onWifiSelectionComplete(bool success);
  void performSync();
  void performUpload();
  void failSync(const char* message);
  bool smartSyncEnabled() const;
  void markAutoReturn();
  void completeAlreadySynced();
  void ensureEpubLoaded();
  void saveProgressAndReturn(int spineIndex, int page);
  void returnToReader();

  // The UiAppHost app hosts the interactive states (SHOWING_RESULT compare
  // rows and the NO_REMOTE_PROGRESS upload prompt) so they get themed
  // rows/buttons and tap-flash; the header stays on GUI.drawHeader for the
  // battery indicator and the purely-informational states keep their raw
  // centered text.
  static void resultScreen(UiScreen& screen, void* user);
  static void onResultRow(const freeink::ui::ActionEvent& event, void* user);
  void buildResultScreen(UiScreen& screen);
  void chooseResultOption();
  void startUpload();
};
