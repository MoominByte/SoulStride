#include "web_ui.h"

#include "../config.h"

// Compiled only in Wi-Fi builds: its globals would otherwise pull the whole
// network stack into the footpod firmware.
#if SOULSTRIDE_ENABLE_WIFI

#include <Arduino.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>

#include <cstdio>
#include <cstring>

#include "../app.h"
#include "../ble/ftms_client.h"
#include "../commands.h"
#include "../treadmill_state.h"
#include "../config.h"
#include "../workout_runner.h"
#include "command.h"
#include "mqtt_bridge.h"
#include "ota_web.h"
#include "wifi_manager.h"
#include "workout.h"

namespace soulstride {

WebUi g_web;

namespace {

const char kIndexHtml[] PROGMEM = R"HTML(<!doctype html><html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>SoulStride</title><style>
*{box-sizing:border-box;font-family:system-ui,sans-serif}
body{margin:0;background:#111;color:#eee;padding:12px;max-width:480px;margin:auto}
h1{font-size:18px;margin:4px 0 10px}
.chips{display:flex;gap:6px;flex-wrap:wrap;margin-bottom:10px}
.chip{padding:4px 10px;border-radius:12px;background:#333;font-size:13px}
.ok{background:#1d5c2e}.bad{background:#6b1f1f}.warn{background:#6b5a1f}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-bottom:10px}
.card{background:#1e1e1e;border-radius:10px;padding:10px;text-align:center}
.big{font-size:40px;font-weight:700}.lbl{font-size:12px;color:#aaa}
button{width:100%;padding:16px;font-size:20px;border:0;border-radius:10px;background:#2b2b2b;color:#eee}
button:active{background:#444}
.row{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-bottom:8px}
.row3{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px;margin-bottom:8px}
.row4{display:grid;grid-template-columns:repeat(4,1fr);gap:6px;margin-bottom:8px}
.start{background:#1d5c2e}.pause{background:#6b5a1f}.stop{background:#7a1f1f}
#msg{min-height:22px;color:#f5c542;margin:8px 0;font-size:15px}
a{color:#8ab4f8}
</style></head><body>
<h1>SoulStride</h1>
<div class="chips"><span id="cWs" class="chip bad">Hors ligne</span><span id="cTm" class="chip">Tapis ?</span><span id="cCtl" class="chip">Contrôle ?</span><span id="cBoot" class="chip">BOOT</span></div>
<div class="grid">
<div class="card"><div class="big" id="spd">-</div><div class="lbl">km/h (consigne <span id="tgt">-</span>)</div></div>
<div class="card"><div class="big" id="inc">-</div><div class="lbl">% inclinaison</div></div>
<div class="card"><div class="big" id="dist">-</div><div class="lbl">km</div></div>
<div class="card"><div class="big" id="el">-</div><div class="lbl">temps</div></div>
</div>
<div id="msg"></div>
<div class="row3"><button class="start" onclick="send('start')">Start</button><button class="pause" onclick="send('pause')">Pause</button><button class="stop" onclick="send('stop')">Stop</button></div>
<div class="row"><button onclick="spd(-0.5)">− 0,5 km/h</button><button onclick="spd(0.5)">+ 0,5 km/h</button></div>
<div class="row4"><button onclick="setSpd(5)">5</button><button onclick="setSpd(8)">8</button><button onclick="setSpd(10)">10</button><button onclick="setSpd(12)">12</button></div>
<div class="row"><button onclick="inc(-1)">− 1 %</button><button onclick="inc(1)">+ 1 %</button></div>
<h1 style="margin-top:16px">Séance</h1>
<div id="wbox" class="card" style="text-align:left;margin-bottom:8px"><div id="winfo" class="lbl">Aucune séance chargée</div><div class="big" id="wstep" style="font-size:24px"></div></div>
<div class="row3"><button onclick="preset(0)">6×1 min</button><button onclick="preset(1)">Côtes</button><button onclick="preset(2)">Progressif</button></div>
<textarea id="wtext" rows="7" style="width:100%;font-size:15px;background:#1e1e1e;color:#eee;border:0;border-radius:10px;padding:8px" placeholder="durée vitesse inclinaison, une étape par ligne&#10;5:00 6 0&#10;1:00 10 1"></textarea>
<div class="row"><button onclick="wload()">Charger</button><button class="start" onclick="send('wstart')">Démarrer la séance</button></div>
<div class="row3"><button class="pause" onclick="send('wpause')">Pause séance</button><button onclick="send('wresume')">Reprendre</button><button class="stop" onclick="send('wstop')">Arrêter séance</button></div>
<p class="lbl">La séance ne démarre jamais la courroie : BOOT + Start d'abord. Si la courroie s'arrête, la séance se met en pause ; « Reprendre » la relance, courroie en marche. Garde l'écran allumé : sans signal du téléphone pendant 5 s, le tapis se met en pause.</p>
<p class="lbl">Start : appuie d'abord sur le bouton BOOT du boîtier (30 s). Si cette page se tait plus de 5 s pendant que tu commandes le tapis, il se met en pause.<br><a href="/setup">Réglages Wi-Fi</a> · <a href="/update">Mise à jour</a></p>
<script>
let ws,st={},tgt=null,tgtInc=null,hb;
const $=id=>document.getElementById(id);
function chip(id,ok,txt,warn){const e=$(id);e.textContent=txt;e.className='chip '+(ok?'ok':(warn?'warn':'bad'))}
function msg(t){$('msg').textContent=t||''}
function send(t){if(ws&&ws.readyState===1){ws.send(t);msg('')}else msg('Pas de connexion')}
function setSpd(v){v=Math.min(14,Math.max(1,Math.round(v*10)/10));tgt=v;$('tgt').textContent=v.toFixed(1);send('speed '+v)}
function spd(d){setSpd((tgt!==null?tgt:(st.spd||0))+d)}
function inc(d){let v=(tgtInc!==null?tgtInc:Math.round(st.inc||0))+d;v=Math.min(10,Math.max(0,v));tgtInc=v;send('incline '+v)}
const PRESETS=[
 (()=>{let l=['5:00 6 0'];for(let i=0;i<6;i++){l.push('1:00 10 1','1:00 6 1')}l.push('5:00 5 0');return l})(),
 (()=>{let l=['5:00 6 0'];for(let i=0;i<5;i++){l.push('2:00 6 6','2:00 6 0')}l.push('5:00 5 0');return l})(),
 ['5:00 6 0','5:00 7 0','5:00 8 0','5:00 9 0','5:00 6 0']];
function preset(i){$('wtext').value=PRESETS[i].join('\n')}
function wload(){const t=$('wtext').value.trim().split(/\n+/).filter(x=>x.trim()).join(';');if(!t){msg('Séance vide');return}send('wload '+t)}
const WST=['Aucune séance','Prête','En cours','En pause','Terminée'];
function fmt(s){s=s|0;const m=(s/60)|0,x=s%60;return m+':'+(x<10?'0':'')+x}
function connect(){
 ws=new WebSocket('ws://'+location.host+'/ws');
 ws.onopen=()=>{chip('cWs',1,'En ligne');clearInterval(hb);hb=setInterval(()=>{if(ws.readyState===1)ws.send('hb')},1000)};
 ws.onclose=()=>{chip('cWs',0,'Hors ligne');clearInterval(hb);setTimeout(connect,1500)};
 ws.onmessage=e=>{const d=JSON.parse(e.data);
  if(d.t==='msg'){msg(d.m);return}
  st=d;$('spd').textContent=d.spd.toFixed(1);$('inc').textContent=d.inc.toFixed(0);
  $('dist').textContent=(d.dist/1000).toFixed(2);$('el').textContent=fmt(d.el);
  if(!d.run){tgt=null;tgtInc=null;$('tgt').textContent='-'}
  chip('cTm',d.tm,d.tm?'Tapis connecté':'Tapis absent');
  chip('cCtl',d.ctl,d.ctl?'Contrôle OK':'Contrôle non demandé',!d.ctl);
  chip('cBoot',d.boot>0,d.boot>0?('BOOT ok '+d.boot+' s'):'BOOT requis pour Start',true);
  $('winfo').textContent=WST[d.wst]+(d.wn?(' — étape '+d.wi+'/'+d.wn):'');
  $('wstep').textContent=(d.wst===2||d.wst===3)?(fmt(d.wr)+' — '+d.wsp.toFixed(1)+' km/h, '+d.winc+' %'):'';
 };
}
connect();
</script></body></html>)HTML";

const char kSetupHtml[] PROGMEM = R"HTML(<!doctype html><html lang="fr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>SoulStride Wi-Fi</title><style>body{font-family:system-ui,sans-serif;background:#111;color:#eee;padding:16px;max-width:420px;margin:auto}input,button{width:100%;padding:12px;margin:6px 0;font-size:17px;border-radius:8px;border:0}button{background:#1d5c2e;color:#fff}</style></head>
<body><h2>Wi-Fi SoulStride</h2><form method="post" action="/setup">
<label>Réseau (SSID)<input name="ssid" maxlength="32" required></label>
<label>Mot de passe<input name="pass" type="password" maxlength="64"></label>
<button type="submit">Enregistrer et redémarrer</button></form>
<h2>MQTT (Home Assistant)</h2><form method="post" action="/mqtt">
<label>Broker (IP ou nom, vide = désactivé)<input name="host" maxlength="63" placeholder="192.168.0.10"></label>
<label>Port<input name="port" inputmode="numeric" maxlength="5" placeholder="1883"></label>
<label>Utilisateur<input name="user" maxlength="63"></label>
<label>Mot de passe<input name="pass" type="password" maxlength="63"></label>
<button type="submit">Enregistrer et redémarrer</button></form>
<p><a href="/" style="color:#8ab4f8">Retour</a></p></body></html>)HTML";

// Handed from the async_tcp task (producer) to loop() (consumer).
struct WebEvent {
  uint32_t client = 0;
  bool disconnected = false;
  Command cmd;
};
SpscMailbox<WebEvent, 16> g_mail;

// "wload" is parsed in the web task (pure function, no shared state) and the
// result handed to loop() through this single slot.
struct PendingWorkout {
  std::atomic<uint8_t> state{0};  // 0 free, 1 filled (owned by loop)
  uint32_t client = 0;
  WorkoutParse result = WorkoutParse::Empty;
  WorkoutStep steps[WorkoutPlayer::kMaxSteps];
  size_t n = 0;
  size_t bad_line = 0;
};
PendingWorkout g_pending;
char g_frame[640];  // only touched from the async_tcp task
uint32_t g_notice_sent = 0;

AsyncWebServer g_server(80);
AsyncWebSocket g_ws("/ws");

// loop()-side session state. The "controller" is the last client that sent
// a real command; only its heartbeats count and only its loss pauses.
uint32_t g_controller = 0;
uint32_t g_last_push_ms = 0;

void onWsEvent(AsyncWebSocket*, AsyncWebSocketClient* client,
               AwsEventType type, void* arg, uint8_t* data, size_t len) {
  WebEvent ev;
  ev.client = client->id();
  if (type == WS_EVT_DISCONNECT) {
    ev.disconnected = true;
    g_mail.push(ev);
    return;
  }
  if (type != WS_EVT_DATA) return;
  const AwsFrameInfo* info = static_cast<AwsFrameInfo*>(arg);
  if (!info->final || info->index != 0 || info->len != len ||
      info->opcode != WS_TEXT)
    return;
  if (len >= sizeof g_frame) {
    log_w("web: frame too long (%u bytes), ignored", unsigned(len));
    return;
  }
  std::memcpy(g_frame, data, len);
  g_frame[len] = '\0';
  if (std::strncmp(g_frame, "wload ", 6) == 0) {
    if (g_pending.state.load(std::memory_order_acquire) != 0) {
      log_w("web: workout load already pending, ignored");
      return;
    }
    g_pending.client = ev.client;
    g_pending.result =
        parseWorkout(g_frame + 6, config::kSafety, g_pending.steps,
                     WorkoutPlayer::kMaxSteps, g_pending.n, g_pending.bad_line);
    g_pending.state.store(1, std::memory_order_release);
    return;
  }
  ev.cmd = parseCommand(g_frame);
  if (!g_mail.push(ev)) log_w("web: mailbox full, command dropped");
}

void sendMessage(uint32_t client, const char* m) {
  char buf[160];
  std::snprintf(buf, sizeof buf, "{\"t\":\"msg\",\"m\":\"%s\"}", m);
  g_ws.text(client, buf);
}

void pushState(uint32_t now_ms) {
  const TreadmillState s = g_state.snapshot();
  const bool running = s.data.has_speed && s.data.speed_kmh >= 0.5f;
  const uint32_t boot_left = (g_safety.startWindowLeftMs(now_ms) + 999u) / 1000u;
  const WorkoutPlayer& p = g_workout.player();
  const bool has_step = p.stepCount() > 0;
  const WorkoutStep cur = has_step ? p.currentStep() : WorkoutStep{};
  char buf[320];
  std::snprintf(buf, sizeof buf,
                "{\"t\":\"st\",\"tm\":%d,\"ctl\":%d,\"run\":%d,\"spd\":%.2f,"
                "\"inc\":%.1f,\"dist\":%lu,\"el\":%u,\"boot\":%lu,"
                "\"wst\":%u,\"wi\":%u,\"wn\":%u,\"wr\":%lu,\"wsp\":%.1f,\"winc\":%.0f}",
                s.connected, s.control_granted, running,
                double(s.data.has_speed ? s.data.speed_kmh : 0),
                double(s.data.has_incline ? s.data.incline_pct : 0),
                static_cast<unsigned long>(s.data.distance_m),
                unsigned(s.data.elapsed_s), static_cast<unsigned long>(boot_left),
                unsigned(p.state()), unsigned(p.stepIndex() + 1),
                unsigned(p.stepCount()),
                static_cast<unsigned long>(p.remainingInStepS(now_ms)),
                double(cur.speed_kmh), double(cur.incline_pct));
  g_ws.textAll(buf);
}

}  // namespace

void WebUi::begin() {
  g_ws.onEvent(onWsEvent);
  g_server.addHandler(&g_ws);
  g_server.on("/", HTTP_GET, [](AsyncWebServerRequest* r) {
    r->send(200, "text/html; charset=utf-8", kIndexHtml);
  });
  g_server.on("/setup", HTTP_GET, [](AsyncWebServerRequest* r) {
    r->send(200, "text/html; charset=utf-8", kSetupHtml);
  });
  g_server.on("/setup", HTTP_POST, [](AsyncWebServerRequest* r) {
    const AsyncWebParameter* ssid = r->getParam("ssid", true);
    const AsyncWebParameter* pass = r->getParam("pass", true);
    if (!ssid || ssid->value().length() == 0 || ssid->value().length() > 32 ||
        (pass && pass->value().length() > 64)) {
      r->send(400, "text/plain; charset=utf-8", "SSID invalide");
      return;
    }
    g_wifi.saveAndRestart(ssid->value().c_str(),
                          pass ? pass->value().c_str() : "");
    r->send(200, "text/html; charset=utf-8",
            "<meta charset=utf-8><body style='font-family:sans-serif'>"
            "Enregistré. SoulStride redémarre et rejoint le réseau. "
            "Ensuite : <b>http://soulstride.local</b></body>");
  });
  g_server.on("/mqtt", HTTP_POST, [](AsyncWebServerRequest* r) {
    auto val = [r](const char* k) -> String {
      const AsyncWebParameter* p = r->getParam(k, true);
      return p ? p->value() : String();
    };
    const String host = val("host"), port = val("port"), user = val("user"), pass = val("pass");
    if (!g_mqtt.saveConfig(host.c_str(), port.c_str(), user.c_str(), pass.c_str())) {
      r->send(400, "text/plain; charset=utf-8", "Réglages MQTT invalides");
      return;
    }
    g_wifi.restartSoon();
    r->send(200, "text/html; charset=utf-8",
            "<meta charset=utf-8><body style='font-family:sans-serif'>"
            "MQTT enregistré. SoulStride redémarre et se connecte au broker.</body>");
  });
  g_ota.begin(g_server);
  g_server.onNotFound([](AsyncWebServerRequest* r) { r->redirect("/"); });
  g_server.begin();
  log_i("Web UI started on port 80");
}

void WebUi::loop(uint32_t now_ms) {
  WebEvent ev;
  while (g_mail.pop(ev)) {
    if (ev.disconnected) {
      if (ev.client == g_controller) {
        log_w("web: controlling phone disconnected -> pausing belt");
        g_ftms.pause();
        g_safety.clearHeartbeat();
        g_controller = 0;
      }
      continue;
    }
    const CommandKind k = ev.cmd.kind;
    if (k == CommandKind::Heartbeat) {
      if (ev.client == g_controller) g_safety.heartbeat(now_ms);
      continue;
    }
    if (k == CommandKind::Speed || k == CommandKind::Incline ||
        k == CommandKind::Start || k == CommandKind::Pause ||
        k == CommandKind::Stop || k == CommandKind::WorkoutStart ||
        k == CommandKind::WorkoutPause || k == CommandKind::WorkoutResume ||
        k == CommandKind::WorkoutStop) {
      if (g_controller != ev.client)
        log_i("web: client %lu now controls the treadmill",
              static_cast<unsigned long>(ev.client));
      g_controller = ev.client;
      g_safety.heartbeat(now_ms);
    }
    if (const char* m = applyCommand(ev.cmd, now_ms)) sendMessage(ev.client, m);
  }

  if (g_pending.state.load(std::memory_order_acquire) == 1) {
    const char* m = workoutLoadParsed(g_pending.result, g_pending.steps,
                                      g_pending.n, g_pending.bad_line);
    if (m) sendMessage(g_pending.client, m);
    g_pending.state.store(0, std::memory_order_release);
  }

  uint32_t seq = 0;
  const char* notice = workoutNotice(seq);
  if (seq != g_notice_sent) {
    g_notice_sent = seq;
    char nb[160];
    std::snprintf(nb, sizeof nb, "{\"t\":\"msg\",\"m\":\"%s\"}", notice);
    g_ws.textAll(nb);
  }

  if (now_ms - g_last_push_ms >= 1000) {
    g_last_push_ms = now_ms;
    pushState(now_ms);
    g_ws.cleanupClients();
  }
}

}  // namespace soulstride

#endif  // SOULSTRIDE_ENABLE_WIFI
