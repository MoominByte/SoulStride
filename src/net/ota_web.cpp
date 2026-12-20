#include "ota_web.h"

#include "../config.h"

#if SOULSTRIDE_ENABLE_WIFI

#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include <Update.h>
#include <esp_ota_ops.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>

#include "command.h"
#include "ota.h"

namespace soulstride {

OtaService g_ota;

namespace {

// Pages are built with snprintf: every literal % is written %%.
const char kOtaHtml[] = R"HTML(<!doctype html><html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>SoulStride mise à jour</title>
<style>body{font-family:system-ui,sans-serif;background:#111;color:#eee;padding:16px;max-width:420px;margin:auto}
input,button{width:100%%;padding:12px;margin:6px 0;font-size:17px;border-radius:8px;border:0}
button{background:#1d5c2e;color:#fff}progress{width:100%%;height:18px}#m{min-height:22px;color:#f5c542;margin:8px 0}
a{color:#8ab4f8}.lbl{font-size:13px;color:#aaa}</style></head><body>
<h2>Mise à jour SoulStride</h2>
<p class="lbl">Version actuelle : <b>%s</b> (partition %s)</p>
<p class="lbl">1. Courroie arrêtée. 2. Appuie sur <b>BOOT</b> sur le boîtier. 3. Envoie le fichier <code>firmware.bin</code> dans les 60 s.</p>
<input type="file" id="f" accept=".bin"><button onclick="up()">Envoyer</button>
<progress id="p" max="100" value="0"></progress><div id="m"></div>
<p><a href="/">Retour</a></p>
<script>
const $=id=>document.getElementById(id);
function up(){const f=$('f').files[0];if(!f){$('m').textContent='Choisis un fichier firmware.bin';return}
const x=new XMLHttpRequest();x.open('POST','/update');
x.upload.onprogress=e=>{if(e.lengthComputable)$('p').value=e.loaded*100/e.total};
x.onload=()=>{$('m').textContent=x.responseText};x.onerror=()=>{$('m').textContent='Connexion perdue'};
fetch('/update/ready').then(a=>a.text().then(t=>{if(!a.ok){$('m').textContent=t;return}
const d=new FormData();d.append('firmware',f,f.name);$('m').textContent='Envoi…';x.send(d)})).catch(()=>{$('m').textContent='Connexion perdue'})}
</script></body></html>)HTML";

char g_page[sizeof kOtaHtml + 64];  // async_tcp task only

struct OtaEvent {
  bool begun = false;  // true: upload accepted; false: upload finished
  bool ok = false;
};
SpscMailbox<OtaEvent, 4> g_events;  // async_tcp -> loop()

// Published by loop() every tick: why an upload would be refused now.
std::atomic<uint8_t> g_gate{uint8_t(OtaRefusal::NoLocalConfirm)};
std::atomic<bool> g_start_blocked{false};

// async_tcp task only.
AsyncWebServerRequest* g_owner = nullptr;  // request writing into flash

// Lives in request->_tempObject (freed by the library with free()).
struct UploadStatus {
  int http;         // 0 = still writing
  const char* msg;
};

void finishUpload(bool ok) {
  g_owner = nullptr;
  OtaEvent ev;
  ev.ok = ok;
  g_events.push(ev);
}

void failUpload(UploadStatus* s, const char* msg) {
  log_e("OTA: %s (%s)", msg, Update.errorString());
  Update.abort();
  *s = {500, msg};
  finishUpload(false);
}

void onUpload(AsyncWebServerRequest* r, const String&, size_t index,
              uint8_t* data, size_t len, bool final) {
  if (index == 0) {
    auto* s = static_cast<UploadStatus*>(std::malloc(sizeof(UploadStatus)));
    if (!s) return;
    *s = {0, nullptr};
    r->_tempObject = s;
    OtaRefusal why = OtaRefusal(g_gate.load());
    if (why == OtaRefusal::None && (g_owner || Update.isRunning())) why = OtaRefusal::Busy;
    if (why != OtaRefusal::None) {
      *s = {403, otaRefusalText(why)};
      log_w("OTA: upload refused: %s", s->msg);
      return;
    }
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
      *s = {500, "Échec du démarrage de la mise à jour"};
      log_e("OTA: begin failed (%s)", Update.errorString());
      return;
    }
    g_owner = r;
    r->onDisconnect([r]() {
      if (g_owner != r) return;
      log_w("OTA: client gone mid-upload, aborted");
      Update.abort();
      finishUpload(false);
    });
    OtaEvent ev;
    ev.begun = true;
    g_events.push(ev);
    log_i("OTA: upload started (%u bytes)", unsigned(r->contentLength()));
  }
  if (r != g_owner) return;
  auto* s = static_cast<UploadStatus*>(r->_tempObject);
  if (len && Update.write(data, len) != len) {
    failUpload(s, "Échec de l'écriture en flash");
    return;
  }
  if (final) {
    // end(true) checks the image header and makes it the next boot partition.
    if (!Update.end(true)) {
      failUpload(s, "Image refusée : ce n'est pas un firmware SoulStride valide");
      return;
    }
    *s = {200, "Mise à jour reçue. SoulStride redémarre dès que la courroie est arrêtée."};
    log_i("OTA: image written (%u bytes)", unsigned(index + len));
    finishUpload(true);
  }
}

void onUploadDone(AsyncWebServerRequest* r) {
  const auto* s = static_cast<const UploadStatus*>(r->_tempObject);
  if (!s) {
    r->send(400, "text/plain; charset=utf-8", "Aucun fichier reçu (champ multipart attendu)");
    return;
  }
  if (s->http == 0) {
    r->send(500, "text/plain; charset=utf-8", "Transfert incomplet");
    return;
  }
  r->send(s->http, "text/plain; charset=utf-8", s->msg);
}

// loop() only.
OtaPolicy g_policy;
bool g_wait_logged = false;

}  // namespace

void OtaService::begin(AsyncWebServer& server) {
  // Cheap pre-check before sending 1.6 MB: the library only answers once the
  // whole body is in, so a refused upload would otherwise transfer it all.
  // Registered before "/update", which would also match this path.
  server.on("/update/ready", HTTP_GET, [](AsyncWebServerRequest* r) {
    OtaRefusal why = OtaRefusal(g_gate.load());
    if (why == OtaRefusal::None && (g_owner || Update.isRunning())) why = OtaRefusal::Busy;
    if (why != OtaRefusal::None) {
      r->send(403, "text/plain; charset=utf-8", otaRefusalText(why));
      return;
    }
    r->send(200, "text/plain; charset=utf-8", "Prêt : envoie le firmware");
  });
  server.on("/update", HTTP_GET, [](AsyncWebServerRequest* r) {
    const esp_partition_t* run = esp_ota_get_running_partition();
    std::snprintf(g_page, sizeof g_page, kOtaHtml, SOULSTRIDE_FW_VERSION,
                  run ? run->label : "?");
    r->send(200, "text/html; charset=utf-8", g_page);
  });
  server.on("/update", HTTP_POST, onUploadDone, onUpload);
}

void OtaService::loop(uint32_t now_ms, bool belt_running) {
  OtaEvent ev;
  while (g_events.pop(ev)) {
    if (ev.begun) g_policy.begun(now_ms);
    else g_policy.finished(now_ms, ev.ok);
  }
  g_policy.tick(now_ms);
  g_gate.store(uint8_t(g_policy.canBegin(now_ms, belt_running)));
  g_start_blocked.store(g_policy.startBlocked());

  if (g_policy.state() == OtaPolicy::State::Ready && belt_running && !g_wait_logged) {
    log_w("OTA: new image ready, reboot waits for the belt to stop");
    g_wait_logged = true;
  }
  if (g_policy.shouldReboot(now_ms, belt_running)) {
    log_w("OTA: rebooting into the new image");
    delay(100);
    ESP.restart();
  }
}

void OtaService::noteLocalConfirm(uint32_t now_ms) { g_policy.noteLocalConfirm(now_ms); }

bool OtaService::startBlocked() const { return g_start_blocked.load(); }

}  // namespace soulstride

#endif  // SOULSTRIDE_ENABLE_WIFI
