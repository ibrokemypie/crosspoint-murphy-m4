#include "HeadlessWifiJoin.h"

#include <Logging.h>
#include <TrustedTime.h>
#include <WiFi.h>
#include <esp_mac.h>

#include <cstdio>

#include "AutoSyncPolicy.h"
#include "WifiCredentialStore.h"

namespace headlesswifi {

bool joinSavedNetwork(const char* reason, const unsigned long timeoutMs, const std::function<bool()>& abort) {
  if (WiFi.status() == WL_CONNECTED) return true;

  auto cred = WIFI_STORE.findCredential(WIFI_STORE.getLastConnectedSsid());
  if (!cred) cred = WIFI_STORE.getCredentialAt(0);
  if (!cred) {
    LOG_INF("WIFI", "Headless join (%s): no saved network", reason);
    return false;
  }

  // The same station setup as WifiSelectionActivity::attemptConnection.
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  uint8_t mac[6] = {};
  if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
    char hostname[sizeof("CrossPoint-Reader-") + 12];
    snprintf(hostname, sizeof(hostname), "CrossPoint-Reader-%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3],
             mac[4], mac[5]);
    WiFi.setHostname(hostname);
  }

  LOG_DBG("WIFI", "Headless join (%s): %s", reason, cred->ssid.c_str());
  const auto begin = [&cred] {
    if (cred->password.empty()) {
      WiFi.begin(cred->ssid.c_str());
    } else {
      WiFi.begin(cred->ssid.c_str(), cred->password.c_str());
    }
  };
  begin();
  const unsigned long joinStart = millis();
  unsigned long lastBegin = joinStart;
  wl_status_t status = WiFi.status();
  while (status != WL_CONNECTED) {
    const unsigned long now = millis();
    if (status == WL_CONNECT_FAILED || status == WL_NO_SSID_AVAIL) {
      const auto action =
          koautosync::onJoinFailureStatus(now - joinStart, now - lastBegin, timeoutMs, AUTO_JOIN_RETRY_GAP_MS);
      if (action == koautosync::JoinFailure::GiveUp) break;
      if (action == koautosync::JoinFailure::Retry) {
        LOG_DBG("WIFI", "Join status %d after %lu ms; retrying %s", static_cast<int>(status), now - joinStart,
                cred->ssid.c_str());
        WiFi.disconnect();
        begin();
        lastBegin = now;
      }
    } else if (now - joinStart >= timeoutMs) {
      break;
    }
    if (abort && abort()) {
      LOG_INF("WIFI", "Headless join (%s): aborted after %lu ms", reason, now - joinStart);
      break;
    }
    delay(100);
    status = WiFi.status();
  }

  if (status != WL_CONNECTED) {
    LOG_INF("WIFI", "Headless join (%s): %s failed after %lu ms (status %d)", reason, cred->ssid.c_str(),
            millis() - joinStart, static_cast<int>(status));
    WiFi.disconnect();
    return false;
  }
  LOG_INF("WIFI", "Headless join (%s): connected to %s in %lu ms", reason, cred->ssid.c_str(), millis() - joinStart);
  trustedtime::startSync();  // as WifiSelectionActivity does on every join
  return true;
}

}  // namespace headlesswifi
