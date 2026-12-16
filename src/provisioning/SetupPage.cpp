#include "SetupPage.h"

namespace airmonitor::provisioning {

// Self-contained (no CDN: during setup the browser has no Internet access).
// Every value from the device is inserted with textContent, never as HTML.
const char kSetupPage[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="it">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Configurazione</title>
<style>
:root{color-scheme:light dark;--bg:#f4f6f8;--card:#fff;--fg:#1d2329;--muted:#66707a;--line:#d5dbe1;--accent:#0b72d9;--ok:#1a7f37;--err:#c62828}
@media (prefers-color-scheme:dark){:root{--bg:#101418;--card:#1a2027;--fg:#e6eaee;--muted:#9aa4ae;--line:#2e3740;--accent:#4aa3ff;--ok:#4cc26a;--err:#ff6b6b}}
*{box-sizing:border-box}
body{margin:0;font:16px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--fg)}
main{max-width:440px;margin:0 auto;padding:24px 16px}
h1{font-size:1.4rem;margin:0 0 4px}
p.sub{color:var(--muted);margin:0 0 20px}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:20px}
label{display:block;font-weight:600;margin:14px 0 4px}
label:first-child{margin-top:0}
.hint{font-weight:400;color:var(--muted);font-size:.85rem}
input,select{width:100%;padding:10px;font:inherit;color:inherit;background:transparent;border:1px solid var(--line);border-radius:8px}
input:focus,select:focus{outline:2px solid var(--accent);border-color:transparent}
.row{display:flex;gap:8px}
.row>*:first-child{flex:1}
button{font:inherit;padding:10px 14px;border-radius:8px;border:1px solid var(--line);background:transparent;color:inherit;cursor:pointer}
button.primary{width:100%;margin-top:20px;background:var(--accent);border-color:var(--accent);color:#fff;font-weight:600}
button:disabled{opacity:.55;cursor:default}
.adv-toggle{display:flex;align-items:center;gap:8px;width:100%;margin-top:18px;padding:8px 0;border:0;border-radius:0;color:var(--muted);text-align:left}
.adv-toggle .chev{display:inline-block;transition:transform .15s}
.adv-toggle[aria-expanded="true"] .chev{transform:rotate(90deg)}
.adv[hidden]{display:none}
.msg{margin-top:16px;padding:12px;border-radius:8px;display:none}
.msg.show{display:block}
.msg.info{border:1px solid var(--line)}
.msg.ok{border:1px solid var(--ok);color:var(--ok)}
.msg.err{border:1px solid var(--err);color:var(--err)}
.bad{border-color:var(--err)}
a{color:var(--accent)}
</style>
</head>
<body>
<main>
<h1>Configurazione</h1>
<p class="sub">Collega il dispositivo alla tua rete Wi-Fi. Le credenziali vengono salvate solo dopo una connessione riuscita.</p>
<form class="card" id="f" autocomplete="off" novalidate>
<label for="ssid">Rete Wi-Fi</label>
<div class="row">
<input id="ssid" name="ssid" list="nets" maxlength="32" required placeholder="Nome della rete">
<button type="button" id="scan" title="Cerca reti">Cerca</button>
</div>
<datalist id="nets"></datalist>
<div class="hint" id="scanInfo">Ricerca reti in corso...</div>

<label for="password">Password Wi-Fi <span class="hint">(vuota per reti aperte)</span></label>
<div class="row">
<input id="password" name="password" type="password" maxlength="63">
<button type="button" id="show">Mostra</button>
</div>

<label for="deviceName">Nome dispositivo</label>
<input id="deviceName" name="deviceName" maxlength="32" required>

<button type="button" class="adv-toggle" id="advToggle" aria-expanded="false" aria-controls="adv"><span class="chev">&#9656;</span> Opzioni avanzate</button>
<div class="adv" id="adv" hidden>
<label for="hostname">Hostname <span class="hint" id="hostHint"></span></label>
<input id="hostname" name="hostname" maxlength="32" required pattern="[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?">

<label for="apiKey">API key sensori remoti <span class="hint">(facoltativa)</span></label>
<div class="row">
<input id="apiKey" name="apiKey" maxlength="64" spellcheck="false">
<button type="button" id="gen">Genera</button>
</div>
<div class="hint">Se impostata, i sensori remoti devono inviarla nell'header X-Api-Key.</div>
</div>

<button class="primary" id="go" type="submit">Verifica e salva</button>
<div class="msg" id="msg" role="status"></div>
</form>
</main>
<script>
(function(){
var $=function(id){return document.getElementById(id)};
var f=$('f'),msg=$('msg'),go=$('go');
var FIELDS=['ssid','password','deviceName','hostname','apiKey'];
var ADVANCED=['hostname','apiKey'];

// Advanced options: hidden until the arrow is pressed.
var advBtn=$('advToggle'),adv=$('adv');
function setAdv(open){adv.hidden=!open;advBtn.setAttribute('aria-expanded',open?'true':'false');}
advBtn.onclick=function(){setAdv(adv.hidden)};

function show(kind,lines){
  msg.className='msg show '+kind;
  msg.textContent='';
  lines.forEach(function(l,i){
    if(i)msg.appendChild(document.createElement('br'));
    if(l&&l.href){var a=document.createElement('a');a.href=l.href;a.textContent=l.href;msg.appendChild(a);}
    else msg.appendChild(document.createTextNode(l));
  });
}
function mark(field){
  FIELDS.forEach(function(k){$(k).classList.toggle('bad',k===field)});
  if(field){if(ADVANCED.indexOf(field)>=0)setAdv(true);$(field).focus();}
}
function api(path,opts){
  return fetch(path,opts).then(function(r){
    return r.json().catch(function(){return {}}).then(function(b){b._code=r.status;return b});
  });
}
function hostHint(){ $('hostHint').textContent='→ http://'+($('hostname').value||'...').toLowerCase()+'.local'; }

// Form defaults from the device.
api('/api/v1/setup/info').then(function(i){
  if(!$('deviceName').value)$('deviceName').value=i.deviceName||'';
  if(!$('hostname').value)$('hostname').value=i.hostname||'';
  hostHint();
}).catch(function(){});
$('hostname').addEventListener('input',hostHint);

// Wi-Fi scan (asynchronous on the device: poll until ready).
var scanTimer=null;
function loadNets(refresh){
  clearTimeout(scanTimer);
  $('scanInfo').textContent='Ricerca reti in corso...';
  api('/api/v1/setup/networks'+(refresh?'?refresh=1':'')).then(function(r){
    if(r.scanning){scanTimer=setTimeout(function(){loadNets(false)},1500);return;}
    var dl=$('nets');dl.textContent='';
    var nets=(r.networks||[]).sort(function(a,b){return b.rssi-a.rssi});
    nets.forEach(function(n){
      var o=document.createElement('option');o.value=n.ssid;
      o.label=n.ssid+'  ('+n.rssi+' dBm'+(n.secure?'':', aperta')+')';
      dl.appendChild(o);
    });
    $('scanInfo').textContent=nets.length?nets.length+' reti trovate: scegli dall\'elenco o scrivi il nome.':'Nessuna rete trovata: scrivi il nome a mano.';
  }).catch(function(){scanTimer=setTimeout(function(){loadNets(false)},3000)});
}
loadNets(false);
$('scan').onclick=function(){loadNets(true)};

$('show').onclick=function(){
  var p=$('password');p.type=p.type==='password'?'text':'password';
  this.textContent=p.type==='password'?'Mostra':'Nascondi';
};
$('gen').onclick=function(){
  var b=new Uint8Array(16);(window.crypto||window.msCrypto).getRandomValues(b);
  $('apiKey').value=Array.prototype.map.call(b,function(x){return ('0'+x.toString(16)).slice(-2)}).join('');
};

// Same rules as the firmware (validate() in Credentials.cpp), for a quick answer.
function check(d){
  if(!d.ssid)return['ssid','Inserisci il nome della rete Wi-Fi.'];
  if(d.password&&d.password.length<8)return['password','La password Wi-Fi deve avere almeno 8 caratteri (vuota per reti aperte).'];
  if(!d.deviceName)return['deviceName','Inserisci il nome del dispositivo.'];
  if(!/^[a-z0-9]([a-z0-9-]*[a-z0-9])?$/.test(d.hostname))return['hostname','Hostname: solo lettere, numeri e "-", non all\'inizio o alla fine.'];
  if(/[^\x21-\x7e]/.test(d.apiKey))return['apiKey','API key: solo caratteri ASCII stampabili, senza spazi.'];
  return null;
}

function busy(on){go.disabled=on;FIELDS.forEach(function(k){$(k).disabled=on});go.textContent=on?'Verifica in corso...':'Verifica e salva';}

var started=0,misses=0;
function poll(){
  api('/api/v1/setup/status').then(function(s){
    misses=0;
    if(s.state==='testing'){
      show('info',['Connessione a "'+s.ssid+'" in corso... ('+Math.round((Date.now()-started)/1000)+' s)']);
      setTimeout(poll,1000);
    }else if(s.state==='saved'){
      var url='http://'+s.hostname+'.local/';
      show('ok',['Connesso a "'+s.ssid+'" (IP '+s.ip+'). Credenziali salvate.',
        'Il dispositivo si riavvia. Collega questo dispositivo alla rete "'+s.ssid+'" e apri:',
        {href:url},'oppure',{href:'http://'+s.ip+'/'}]);
      go.textContent='Configurazione completata';
    }else if(s.state==='failed'){
      busy(false);
      show('err',['Connessione non riuscita: '+s.error+'.','Nulla è stato salvato: correggi i dati e riprova.']);
      mark(/password/.test(s.error)?'password':'ssid');
    }else{busy(false);}
  }).catch(function(){
    // When the device joins the router the access point may change channel:
    // the phone drops off for a few seconds, keep trying.
    misses++;
    if(misses<30){
      show('info',['Collegamento al dispositivo perso per un momento (cambio di canale Wi-Fi), riprovo...']);
      setTimeout(poll,2000);
    }else{
      var h=$('hostname').value.toLowerCase();
      show('info',['Non riesco più a raggiungere il dispositivo.',
        'Se la rete "'+$('ssid').value+'" è stata accettata, il dispositivo è già operativo: collegati a quella rete e apri',
        {href:'http://'+h+'.local/'},
        'Altrimenti ricollegati alla rete di configurazione e riprova.']);
      busy(false);
    }
  });
}

f.addEventListener('submit',function(e){
  e.preventDefault();
  var d={};FIELDS.forEach(function(k){d[k]=$(k).value});
  d.ssid=d.ssid.trim();d.deviceName=d.deviceName.trim();d.hostname=d.hostname.trim().toLowerCase();
  var bad=check(d);
  if(bad){mark(bad[0]);show('err',[bad[1]]);return;}
  mark(null);busy(true);
  show('info',['Avvio verifica...']);
  api('/api/v1/setup/connect',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(d)}).then(function(r){
    if(r._code===202||r._code===409){started=Date.now();setTimeout(poll,1000);return;}
    busy(false);mark(r.field||null);show('err',[r.error||'Errore '+r._code]);
  }).catch(function(){busy(false);show('err',['Dispositivo non raggiungibile.'])});
});
})();
</script>
</body>
</html>
)HTML";

} // namespace airmonitor::provisioning
