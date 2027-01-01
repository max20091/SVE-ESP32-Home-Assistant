#pragma once
#include <Arduino.h>
static const char kOtaUi[] PROGMEM = R"OTAHTML(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="dark">
<meta name="theme-color" content="#0a1120">
<title>Solar Inverter · Firmware update</title>
<style>:root{--bg:#0a1120;--line:#1e2c45;--line-2:#26364f;--text:#e8eef8;--muted:#9cafc8;--faint:#7f91aa;--accent:#38bdf8;--green:#34d399;--red:#f87171;--radius:14px;color-scheme:dark}*{box-sizing:border-box}html{-webkit-text-size-adjust:100%}body{margin:0;min-height:100vh;background:radial-gradient(900px 480px at 85% -8%,rgba(14,116,144,.34) 0%,rgba(10,17,32,0) 62%),radial-gradient(700px 420px at 0% 0%,rgba(30,64,175,.20) 0%,rgba(10,17,32,0) 60%),var(--bg);color:var(--text);font:15px/1.45 ui-sans-serif,system-ui,-apple-system,"Segoe UI",Roboto,Helvetica,Arial,sans-serif}h1,h2,h3,p,dl,dd,dt{margin:0}h1,h2,h3{font-weight:650}button,input{font:inherit}[hidden]{display:none !important}:focus-visible{outline:2px solid var(--accent);outline-offset:2px}.wrap{width:100%;max-width:860px;margin:0 auto;padding:14px}.sr-only{position:absolute;width:1px;height:1px;padding:0;margin:-1px;overflow:hidden;clip:rect(0,0,0,0);white-space:nowrap;border:0}.top{position:sticky;top:0;z-index:20;background:rgba(10,17,32,.86);border-bottom:1px solid var(--line);backdrop-filter:blur(10px);-webkit-backdrop-filter:blur(10px)}.top-inner{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:8px 16px;padding-top:11px;padding-bottom:11px}.brand h1{font-size:17px;line-height:1.2}.brand .sub{font-size:12px;color:var(--muted);margin-top:1px}main{padding-top:14px;padding-bottom:24px}.card{background:linear-gradient(180deg,rgba(19,30,50,.94),rgba(13,22,39,.94));border:1px solid var(--line);border-radius:var(--radius);padding:15px;margin-bottom:14px;box-shadow:0 12px 30px rgba(2,6,16,.28)}.meta-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:10px 18px}.meta-grid dt{font-size:11.5px;letter-spacing:.06em;text-transform:uppercase;color:var(--faint)}.meta-grid dd{margin-top:2px;font-size:13.5px;font-weight:600;overflow-wrap:anywhere;font-variant-numeric:tabular-nums}.chip{display:inline-flex;align-items:center;gap:6px;padding:3px 9px;border-radius:999px;border:1px solid var(--line);background:#0d1729;color:var(--muted);font-size:11.5px;font-weight:600;letter-spacing:.02em;white-space:nowrap}.chip.ok{color:#6ee7b7;border-color:rgba(52,211,153,.35);background:rgba(52,211,153,.09)}.chip.bad{color:#fca5a5;border-color:rgba(248,113,113,.35);background:rgba(248,113,113,.09)}.chip.info{color:#7dd3fc;border-color:rgba(56,189,248,.35);background:rgba(56,189,248,.09)}.pill{display:inline-flex;align-items:center;gap:7px;padding:5px 11px;border-radius:999px;border:1px solid var(--line);background:rgba(17,27,46,.75);font-size:12.5px;color:var(--muted);white-space:nowrap;text-decoration:none}.pill.link{color:var(--accent)}.card h2{font-size:13px;letter-spacing:.08em;text-transform:uppercase;color:var(--muted);margin-bottom:10px}.note{font-size:12.5px;color:var(--faint);line-height:1.5;margin:8px 0}.field-label{display:block;margin:10px 0 7px;font-size:13px;font-weight:650}.unlock{display:flex;flex-wrap:wrap;gap:8px;margin-top:8px}.unlock input{flex:1 1 220px;min-width:0;min-height:44px;background:#0b1424;border:1px solid var(--line-2);border-radius:10px;color:var(--text);padding:9px 11px;font-size:16px;outline:none}.btn{appearance:none;-webkit-appearance:none;border:1px solid var(--line-2);background:#16243c;color:var(--text);border-radius:10px;padding:9px 14px;min-height:44px;font-size:14px;font-weight:600;cursor:pointer;touch-action:manipulation;transition:background .15s ease,border-color .15s ease,opacity .15s ease;white-space:nowrap;flex:0 0 auto}.btn:hover{background:#1c2d49;border-color:#33496b}.btn.primary{background:linear-gradient(180deg,#38bdf8,#0ea5e9);border-color:#0ea5e9;color:#04121f}.btn.primary:hover{background:linear-gradient(180deg,#67e8f9,#38bdf8);border-color:#38bdf8}.btn:disabled{opacity:.55;cursor:not-allowed}h3{font-size:14px;margin:16px 0 4px}progress{display:block;width:100%;height:12px;margin-top:10px;accent-color:var(--accent)}.status{font-size:13px;min-height:1.3em;margin-top:8px;overflow-wrap:anywhere;color:var(--muted)}.status.ok{color:#6ee7b7}.status.err{color:#fca5a5}.foot{padding:14px;text-align:center;color:var(--faint);font-size:12px}@media (prefers-reduced-motion:reduce){*{transition:none !important}}@media (max-width:420px){.wrap{padding-left:11px;padding-right:11px}.card{padding:13px}}</style>
</head>
<body>
<header class="top">
<div class="wrap top-inner">
<div class="brand">
<h1>Firmware update</h1>
<p class="sub">SVE Headless Bridge</p>
</div>
<a class="pill link" href="/">Back to dashboard</a>
</div>
</header>
<main class="wrap">
<section class="card" aria-label="Firmware status">
<dl class="meta-grid">
<div><dt>Installed</dt><dd id="cur-fw">—</dd></div>
<div><dt>Current build</dt><dd id="cur-build">—</dd></div>
<div><dt>Flash layout</dt><dd id="target">Detecting…</dd></div>
<div><dt>Release</dt><dd id="rel-fw">Loading…</dd></div>
<div><dt>Release build</dt><dd id="rel-build">Loading…</dd></div>
<div><dt>Update</dt><dd><span id="rel-state" class="chip">Checking…</span></dd></div>
</dl>
</section>
<section class="card">
<h2>Update the ESP32 bridge</h2>
<p class="note" id="rel-info" aria-live="polite">Loading the latest public release…</p>
<h3>1. Unlock</h3>
<p class="note">Enter the inverter installer password used by the bridge's settings page. The bridge checks it against the inverter, so the inverter must be online. This page does not store the password.</p>
<label class="field-label" for="pw">Installer password</label>
<div class="unlock">
<input id="pw" type="password" autocomplete="off" autocapitalize="none" spellcheck="false">
<button id="unlock" class="btn" type="button">Unlock</button>
</div>
<p id="unlock-status" class="status" role="status" aria-live="polite"></p>
<h3>2. Install</h3>
<button id="install" class="btn primary" type="button" disabled>Install release</button>
<progress id="progress" max="100" value="0" hidden aria-label="Update progress"></progress>
<p id="install-status" class="status" role="status" aria-live="polite"></p>
<p class="note">The bridge downloads the matched application image from GitHub Pages, writes it to the inactive OTA slot, and reboots. Only the ESP32 is updated; the solar inverter's firmware is not touched. Keep the bridge powered and this tab open during the update. Partition-table changes still require a USB flash.</p>
</section>
<p class="foot">SVE Headless Bridge · local update page</p>
</main>
<noscript><p class="foot">JavaScript is required to update the firmware.</p></noscript>
<script>
(function(){
"use strict";
var RELEASE_BASE = "https://max20091.github.io/SVE-ESP32-Home-Assistant/";
var SOURCES = {
  "16mb": {label:"16 MB", info:"build-info.json", fw:"fw/firmware.bin"},
  "8mb": {label:"8 MB", info:"build-info-8mb.json", fw:"fw-8mb/firmware.bin"},
  "4mb": {label:"4 MB", info:"build-info-4mb.json", fw:"fw-4mb/firmware.bin"}
};
var S = { current:null, release:null, target:null, token:"", busy:false };
function $(id){ return document.getElementById(id); }
function show(id, message, kind){
  var el=$(id);
  if(!el) return;
  el.textContent=message;
  if(kind!==undefined) el.className="status"+(kind?" "+kind:"");
}
function setChip(id, message, kind){
  var el=$(id);
  if(!el) return;
  el.textContent=message;
  el.className="chip"+(kind?" "+kind:"");
}
function bytes(n){
  if(typeof n!=="number" || !isFinite(n)) return "";
  if(n>=1048576) return (n/1048576).toFixed(2)+" MB";
  if(n>=1024) return (n/1024).toFixed(1)+" KB";
  return n+" B";
}
function timeoutFetch(url, options, ms){
  var ctrl=new AbortController();
  var timer=setTimeout(function(){ ctrl.abort(); }, ms);
  var opts=Object.assign({}, options||{});
  opts.signal=ctrl.signal;
  return fetch(url, opts).finally(function(){ clearTimeout(timer); });
}
function getJson(url, ms){
  return timeoutFetch(url, {cache:"no-store"}, ms||20000).then(function(res){
    if(!res.ok) throw new Error("HTTP "+res.status);
    return res.json();
  });
}
function postJson(url, body){
  return timeoutFetch(url, {method:"POST", cache:"no-store", headers:{"Content-Type":"application/json"}, body:JSON.stringify(body)}, 20000).then(function(res){
    return res.text().then(function(text){
      var data=null;
      try { data=text?JSON.parse(text):null; } catch(e){}
      return {status:res.status, data:data};
    });
  });
}
function isCurrentRelease(){
  return !!(S.current && S.release && S.current.fw===S.release.firmware_version && S.current.build===S.release.build_stamp);
}
function syncButtons(){
  var unlockEl=$("unlock"), installEl=$("install");
  unlockEl.disabled=S.busy || !!S.token;
  unlockEl.textContent=S.token ? "Unlocked" : "Unlock";
  installEl.disabled=S.busy || !S.token || !S.release || !S.target || isCurrentRelease();
  if(S.release && S.target){
    installEl.textContent=isCurrentRelease() ? "Up to date" : "Install "+S.release.firmware_version;
  }
}
function showCurrent(){
  if(!S.current) return;
  $("cur-fw").textContent=S.current.fw || "unknown";
  $("cur-build").textContent=S.current.build || "—";
}
function showRelease(){
  if(!S.release || !S.target) return;
  $("rel-fw").textContent=S.release.firmware_version || "unknown";
  $("rel-build").textContent=S.release.build_stamp || "—";
  var same=isCurrentRelease();
  setChip("rel-state", same?"Up to date":"Update available", same?"ok":"info");
  $("rel-info").textContent="Public "+SOURCES[S.target].label+" release ("+bytes(S.release.firmware_size)+") from GitHub Pages. The bridge will reboot after installing.";
}
function releaseError(message){
  setChip("rel-state", "Unavailable", "bad");
  $("rel-info").textContent=message;
  show("install-status", "", "");
  syncButtons();
}
function resetUnlock(message, kind){
  S.token="";
  if(message) show("unlock-status", message, kind || "err");
  syncButtons();
}
async function load(){
  try {
    var values=await Promise.all([getJson("/api/info"), getJson("/api/state")]);
    var info=values[0], current=values[1];
    S.current=current;
    showCurrent();
    var target=info && info.ota_target;
    if(!target || !SOURCES[target]){
      $("target").textContent=target || "unknown";
      releaseError("This bridge flash layout is not supported by the public OTA page.");
      return;
    }
    S.target=target;
    $("target").textContent=SOURCES[target].label;
    var release=await getJson(RELEASE_BASE+SOURCES[target].info, 20000);
    if(!release || release.target!==target) throw new Error("release target mismatch");
    S.release=release;
    showRelease();
    syncButtons();
  } catch(e) {
    releaseError("Could not load the release from GitHub Pages. Check internet access and reload.");
  }
}
function unlock(){
  if(S.busy) return;
  var input=$("pw");
  if(!input.value){ show("unlock-status", "Enter the installer password.", "err"); input.focus(); return; }
  $("unlock").disabled=true;
  show("unlock-status", "Checking password…", "");
  postJson("/api/settings/unlock", {password:input.value}).then(function(r){
    if(r.status===200 && r.data && r.data.ok===true && typeof r.data.token==="string"){
      S.token=r.data.token;
      input.value="";
      show("unlock-status", "Unlocked for this update session.", "ok");
      syncButtons();
      return;
    }
    var err=r.data && r.data.error;
    if(r.status===401 || err==="bad_password") show("unlock-status", "Incorrect installer password.", "err");
    else if(r.status===429 || err==="rate_limited") show("unlock-status", "Too many attempts. Wait a moment and try again.", "err");
    else if(r.status===503 || err==="inverter_offline") show("unlock-status", "The inverter is offline; the bridge cannot verify the installer password right now.", "err");
    else show("unlock-status", "Unlock failed (HTTP "+r.status+").", "err");
    $("unlock").disabled=false;
  }).catch(function(){
    $("unlock").disabled=false;
    show("unlock-status", "The bridge did not answer. Check the LAN connection.", "err");
  });
}
function upload(blob){
  return new Promise(function(resolve){
    var xhr=new XMLHttpRequest();
    var form=new FormData();
    var sentAll=false;
    form.append("firmware", blob, "firmware.bin");
    xhr.open("POST", "/update");
    xhr.setRequestHeader("X-SVE-Token", S.token);
    xhr.responseType="text";
    xhr.upload.onprogress=function(ev){
      if(ev.lengthComputable) $("progress").value=Math.round(ev.loaded/ev.total*100);
    };
    xhr.upload.onload=function(){ sentAll=true; };
    xhr.onload=function(){ resolve({status:xhr.status, text:xhr.responseText || "", sentAll:sentAll}); };
    xhr.onerror=function(){ resolve({status:0, text:"", sentAll:sentAll}); };
    xhr.onabort=function(){ resolve({status:-1, text:"", sentAll:false}); };
    xhr.send(form);
  });
}
function sleep(ms){ return new Promise(function(resolve){ setTimeout(resolve, ms); }); }
function guard(ev){ if(!S.busy) return; ev.preventDefault(); ev.returnValue=""; }
window.addEventListener("beforeunload", guard);
async function install(){
  if(S.busy || !S.release || !S.target || isCurrentRelease()) return;
  if(!S.token){ show("install-status", "Unlock with the installer password first.", "err"); return; }
  var rel=S.release;
  if(!window.confirm("Install "+rel.firmware_version+" (build "+rel.build_stamp+") on the ESP32 bridge? The bridge will reboot. The solar inverter is not updated.")) return;
  S.busy=true;
  syncButtons();
  $("progress").hidden=false;
  $("progress").removeAttribute("value");
  show("install-status", "Downloading the release image from GitHub Pages…", "");
  try {
    var response=await timeoutFetch(RELEASE_BASE+SOURCES[S.target].fw, {cache:"no-store"}, 60000);
    if(!response.ok) throw new Error("download failed (HTTP "+response.status+")");
    var buffer=await response.arrayBuffer();
    if(buffer.byteLength!==rel.firmware_size) throw new Error("downloaded size does not match the release metadata");
    $("progress").value=0;
    show("install-status", "Uploading to the bridge…", "");
    var result=await upload(new Blob([buffer], {type:"application/octet-stream"}));
    if(result.status===401){
      S.busy=false;
      $("progress").hidden=true;
      resetUnlock("Session expired. Unlock again before installing.", "err");
      show("install-status", "Session expired. Unlock again.", "err");
      return;
    }
    if(result.status===-1) throw new Error("upload was canceled");
    if(result.status>=400) throw new Error("upload failed (HTTP "+result.status+")");
    if(result.status===200){
      if(result.text.indexOf("FAILED")>=0) throw new Error("the bridge rejected the firmware image");
      if(result.text.indexOf("OK")<0) throw new Error("unexpected bridge response");
    } else if(!(result.status===0 && result.sentAll)){
      throw new Error("upload failed");
    }
    $("progress").value=100;
    show("install-status", "Upload complete. Waiting for the bridge to reboot…", "");
    var deadline=Date.now()+90000;
    var ok=false;
    while(Date.now()<deadline){
      await sleep(1500);
      try {
        var state=await getJson("/api/state", 6000);
        if(state && state.fw===rel.firmware_version && state.build===rel.build_stamp){
          S.current=state;
          ok=true;
          break;
        }
      } catch(e){}
    }
    if(!ok) throw new Error("the bridge did not come back with the new build");
    showCurrent();
    S.busy=false;
    resetUnlock("Bridge rebooted. Unlock again to run another update.", "");
    show("install-status", "Updated to "+rel.firmware_version+" ("+rel.build_stamp+").", "ok");
    showRelease();
    syncButtons();
  } catch(e){
    S.busy=false;
    $("progress").hidden=true;
    show("install-status", "Update failed: "+e.message+". Wait for the bridge to settle, then reload this page.", "err");
    syncButtons();
  }
}
function init(){
  $("pw").addEventListener("keydown", function(ev){ if(ev.key==="Enter"){ ev.preventDefault(); unlock(); } });
  $("unlock").addEventListener("click", unlock);
  $("install").addEventListener("click", install);
  syncButtons();
  load();
}
if(document.readyState==="loading") document.addEventListener("DOMContentLoaded", init);
else init();
})();
</script>
</body>
</html>
)OTAHTML";
