#include "wifi_manager.h"

#include "../config.h"

// Compiled only in Wi-Fi builds: its globals would otherwise pull the whole
// network stack into the footpod firmware.
#if SOULSTRIDE_ENABLE_WIFI

#include <Arduino.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>

#include <cstring>

#include "../config.h"

namespace soulstride {

WifiManager g_wifi;

void WifiManager::begin() {
  Preferences prefs;
  prefs.begin("wifi", true);
  prefs.getString("ssid", ssid_, sizeof ssid_);
  prefs.getString("pass", pass_, sizeof pass_);
  prefs.end();
  have_creds_ = ssid_[0] != '\0';

  WiFi.setHostname(config::kHostname);
  WiFi.persistent(false);
  if (!have_creds_) {
    log_i("Wi-Fi: no credentials stored");
    startAp();
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid_, pass_);
  since_ms_ = millis();
  log_i("Wi-Fi: connecting to '%s'", ssid_);
}

void WifiManager::startAp() {
  WiFi.mode(have_creds_ ? WIFI_AP_STA : WIFI_AP);  // keep trying the STA
  WiFi.softAP(config::kSetupApSsid, config::kSetupApPassword);
  ap_ = true;
  log_i("Wi-Fi: setup AP '%s' (password '%s') -> http://%s/setup",
        config::kSetupApSsid, config::kSetupApPassword,
        WiFi.softAPIP().toString().c_str());
}

void WifiManager::loop(uint32_t now_ms) {
  const uint32_t restart_at = restart_at_ms_.load();
  if (restart_at && int32_t(now_ms - restart_at) >= 0) {
    log_i("Wi-Fi: restarting with new settings");
    ESP.restart();
  }
  if (!have_creds_) return;

  const bool up = WiFi.status() == WL_CONNECTED;
  if (up && !sta_up_) {
    log_i("Wi-Fi: connected, http://%s.local or http://%s",
          config::kHostname, WiFi.localIP().toString().c_str());
    if (!mdns_ && MDNS.begin(config::kHostname)) {
      MDNS.addService("http", "tcp", 80);
      mdns_ = true;
    }
    if (ap_) {  // network found: drop the setup AP
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_STA);
      ap_ = false;
    }
  } else if (!up && sta_up_) {
    log_w("Wi-Fi: connection lost, reconnecting");
    since_ms_ = now_ms;
  }
  sta_up_ = up;

  if (!up && !ap_ && now_ms - since_ms_ > config::kWifiConnectTimeoutMs) {
    log_w("Wi-Fi: '%s' unreachable", ssid_);
    startAp();
  }
}

void WifiManager::saveAndRestart(const char* ssid, const char* pass) {
  Preferences prefs;
  prefs.begin("wifi", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
  restartSoon();
}

void WifiManager::restartSoon() {
  const uint32_t at = millis() + 1500;  // let the HTTP answer go out first
  restart_at_ms_.store(at ? at : 1);
}

}  // namespace soulstride

#endif  // SOULSTRIDE_ENABLE_WIFI
