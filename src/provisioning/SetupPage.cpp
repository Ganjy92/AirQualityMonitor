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
:root{color-scheme:light dark;--bg:#f4f6f8;--card:#fff;--fg:#1d2329;--muted:#66707a;--line:#d5dbe1;--accent:#0b72d9;--sel:rgba(11,114,217,.12);--ok:#1a7f37;--err:#c62828}
@media (prefers-color-scheme:dark){:root{--bg:#101418;--card:#1a2027;--fg:#e6eaee;--muted:#9aa4ae;--line:#2e3740;--accent:#4aa3ff;--sel:rgba(74,163,255,.16);--ok:#4cc26a;--err:#ff6b6b}}
*{box-sizing:border-box}
body{margin:0;font:16px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--fg)}
main{max-width:440px;margin:0 auto;padding:24px 16px}
h1{font-size:1.4rem;margin:0 0 4px}
p.sub{color:var(--muted);margin:0 0 20px}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:20px}
label{display:block;font-weight:600;margin:14px 0 4px}
label:first-child{margin-top:0}
.hint{font-weight:400;color:var(--muted);font-size:.85rem}
input{width:100%;padding:10px;font:inherit;color:inherit;background:transparent;border:1px solid var(--line);border-radius:8px}
input:focus{outline:2px solid var(--accent);border-color:transparent}
.row{display:flex;gap:8px}
.row>*:first-child{flex:1}
button{font:inherit;padding:10px 14px;border-radius:8px;border:1px solid var(--line);background:transparent;color:inherit;cursor:pointer}
button.primary{width:100%;margin-top:20px;background:var(--accent);border-color:var(--accent);color:#fff;font-weight:600}
button:disabled{opacity:.55;cursor:default}
.nets{border:1px solid var(--line);border-radius:8px;max-height:260px;overflow-y:auto}
.net{display:flex;align-items:center;gap:10px;width:100%;padding:11px 12px;border:0;border-bottom:1px solid var(--line);border-radius:0;text-align:left}
.net:last-child{border-bottom:0}
.net.sel{background:var(--sel);font-weight:600}
.net .name{flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.net .lock{font-size:.85rem;color:var(--muted)}
.bars{display:inline-flex;align-items:flex-end;gap:2px;height:14px}
.bars i{display:block;width:4px;background:var(--line);border-radius:1px}
.bars i:nth-child(1){height:4px}.bars i:nth-child(2){height:7px}.bars i:nth-child(3){height:10px}.bars i:nth-child(4){height:14px}
.bars i.on{background:var(--fg)}
.empty{padding:14px 12px;color:var(--muted)}
.netbar{display:flex;justify-content:space-between;align-items:center;margin-top:6px}
.netbar button{padding:6px 10px;font-size:.9rem}
.adv-toggle{display:flex;align-items:center;gap:8px;width:100%;margin-top:18px;padding:8px 0;border:0;border-radius:0;color:var(--muted);text-align:left}
.adv-toggle .chev{display:inline-block;transition:transform .15s}
.adv-toggle[aria-expanded="true"] .chev{transform:rotate(90deg)}
.adv[hidden]{display:none}
.msg{margin-top:16px;padding:12px;border-radius:8px;display:none}
.msg.show{display:block}
.msg.info{border:1px solid var(--line)}
.msg.ok{border:1px solid var(--ok);color:var(--ok)}
.msg.err{border:1px solid var(--err);color:var(--err)}
.banner{margin:0 0 16px}
.bad{border-color:var(--err)}
a{color:var(--accent)}
</style>
</head>
<body>
<main>
<h1>Configurazione</h1>
<p class="sub">Collega il dispositivo alla tua rete Wi-Fi.</p>
<div class="msg err banner" id="lastErr" role="alert"></div>
<form class="card" id="f" autocomplete="off" novalidate>
<label>Rete Wi-Fi</label>
<div class="nets" id="nets" role="listbox" aria-label="Reti disponibili"><div class="empty">Ricerca reti in corso...</div></div>
<div class="netbar"><span class="hint" id="scanInfo"></span><button type="button" id="scan">&#8635; Aggiorna</button></div>
<input id="ssid" name="ssid" maxlength="32" required placeholder="oppure scrivi il nome (rete nascosta)" style="margin-top:8px">

<label for="password">Password Wi-Fi <span class="hint" id="pwdHint">(vuota per reti aperte)</span></label>
<div class="row">
<input id="password" name="password" type="password" maxlength="63">
<button type="button" id="show">Mostra</button>
</div>

<label for="deviceName">Nome dispositivo</label>
<input id="deviceName" name="deviceName" maxlength="32" required>

<button type="button" class="adv-toggle" id="advToggle" aria-expanded="false" aria-controls="adv"><span class="chev">&#9656;</span> Opzioni avanzate</button>
<div class="adv" id="adv" hidden>
<label for="hostname">Hostname <span class="hint" id="hostHint"></span></label>
<input id="hostname" name="hostname" maxlength="32" required>

<label for="apiKey">API key sensori remoti <span class="hint">(facoltativa)</span></label>
<div class="row">
<input id="apiKey" name="apiKey" maxlength="64" spellcheck="false">
<button type="button" id="gen">Genera</button>
</div>
<div class="hint">Se impostata, i sensori remoti devono inviarla nell'header X-Api-Key.</div>
</div>

<button class="primary" id="go" type="submit">Salva e collega</button>
<div class="msg" id="msg" role="status"></div>
</form>
</main>
<script>
(function(){
var $=function(id){return document.getElementById(id)};
var f=$('f'),msg=$('msg'),go=$('go');
var FIELDS=['ssid','password','deviceName','hostname','apiKey'];
var ADVANCED=['hostname','apiKey'];
var apName='airmonitor-setup';

// Advanced options: hidden until the arrow is pressed.
var advBtn=$('advToggle'),adv=$('adv');
function setAdv(open){adv.hidden=!open;advBtn.setAttribute('aria-expanded',open?'true':'false');}
advBtn.onclick=function(){setAdv(adv.hidden)};

function fill(el,lines){
  el.textContent='';
  lines.forEach(function(l,i){
    if(i)el.appendChild(document.createElement('br'));
    if(l&&l.href){var a=document.createElement('a');a.href=l.href;a.textContent=l.href;el.appendChild(a);}
    else el.appendChild(document.createTextNode(l));
  });
}
function show(kind,lines){msg.className='msg show '+kind;fill(msg,lines);}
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
$('hostname').addEventListener('input',hostHint);

// Defaults, or the values of the attempt that did not connect.
api('/api/v1/setup/info').then(function(i){
  if(i.apName)apName=i.apName;
  ['ssid','deviceName','hostname','apiKey'].forEach(function(k){if(i[k]&&!$(k).value)$(k).value=i[k];});
  if(i.apiKey)setAdv(true);
  hostHint();highlight();
  if(i.lastError){
    var b=$('lastErr');b.classList.add('show');
    fill(b,['La connessione a "'+i.ssid+'" non è riuscita: '+i.lastError+'.','Controlla i dati, inserisci di nuovo la password e salva.']);
    $('password').focus();
  }
}).catch(function(){hostHint();});

// ---- network list
var networks=[];
function bars(rssi){
  var n=rssi>-55?4:rssi>-65?3:rssi>-75?2:1,s=document.createElement('span');
  s.className='bars';s.title=rssi+' dBm';
  for(var k=1;k<=4;k++){var i=document.createElement('i');if(k<=n)i.className='on';s.appendChild(i);}
  return s;
}
function highlight(){
  var cur=$('ssid').value;
  Array.prototype.forEach.call($('nets').children,function(el){
    var on=el.dataset&&el.dataset.ssid===cur;el.classList.toggle('sel',!!on);el.setAttribute('aria-selected',on?'true':'false');
  });
  var n=networks.filter(function(x){return x.ssid===cur})[0];
  $('pwdHint').textContent=n&&!n.secure?'(rete aperta: lascia vuota)':'(vuota per reti aperte)';
}
function pick(n){
  $('ssid').value=n.ssid;highlight();
  if(n.secure){$('password').focus();}else{$('password').value='';}
}
function render(){
  var box=$('nets');box.textContent='';
  if(!networks.length){var e=document.createElement('div');e.className='empty';e.textContent='Nessuna rete trovata: premi Aggiorna o scrivi il nome qui sotto.';box.appendChild(e);return;}
  networks.forEach(function(n){
    var b=document.createElement('button');b.type='button';b.className='net';b.dataset.ssid=n.ssid;b.setAttribute('role','option');
    var nm=document.createElement('span');nm.className='name';nm.textContent=n.ssid;b.appendChild(nm);
    if(n.secure){var l=document.createElement('span');l.className='lock';l.textContent='🔒';l.title='Protetta';b.appendChild(l);}
    b.appendChild(bars(n.rssi));
    b.onclick=function(){pick(n)};
    box.appendChild(b);
  });
  highlight();
}
var scanTimer=null;
function loadNets(refresh){
  clearTimeout(scanTimer);
  $('scanInfo').textContent='Ricerca in corso...';$('scan').disabled=true;
  api('/api/v1/setup/networks'+(refresh?'?refresh=1':'')).then(function(r){
    if(r.scanning){scanTimer=setTimeout(function(){loadNets(false)},1500);return;}
    networks=(r.networks||[]).sort(function(a,b){return b.rssi-a.rssi});
    $('scanInfo').textContent=networks.length?networks.length+' reti trovate':'';
    $('scan').disabled=false;render();
  }).catch(function(){scanTimer=setTimeout(function(){loadNets(false)},3000)});
}
loadNets(false);
$('scan').onclick=function(){loadNets(true)};
$('ssid').addEventListener('input',highlight);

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
  if(!d.ssid)return['ssid','Scegli una rete dall\'elenco o scrivine il nome.'];
  if(d.password&&d.password.length<8)return['password','La password Wi-Fi deve avere almeno 8 caratteri (vuota per reti aperte).'];
  if(!d.deviceName)return['deviceName','Inserisci il nome del dispositivo.'];
  if(!/^[a-z0-9]([a-z0-9-]*[a-z0-9])?$/.test(d.hostname))return['hostname','Hostname: solo lettere, numeri e "-", non all\'inizio o alla fine.'];
  if(/[^\x21-\x7e]/.test(d.apiKey))return['apiKey','API key: solo caratteri ASCII stampabili, senza spazi.'];
  return null;
}

f.addEventListener('submit',function(e){
  e.preventDefault();
  var d={};FIELDS.forEach(function(k){d[k]=$(k).value});
  d.ssid=d.ssid.trim();d.deviceName=d.deviceName.trim();d.hostname=d.hostname.trim().toLowerCase();
  var bad=check(d);
  if(bad){mark(bad[0]);show('err',[bad[1]]);return;}
  mark(null);go.disabled=true;
  api('/api/v1/setup/save',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(d)}).then(function(r){
    if(r._code===200){
      $('lastErr').classList.remove('show');
      FIELDS.forEach(function(k){$(k).disabled=true});
      go.textContent='Salvato';
      show('ok',['Credenziali salvate. Il dispositivo si riavvia e si collega a "'+d.ssid+'".',
        'Collega questo telefono o PC alla rete "'+d.ssid+'" e apri:',{href:'http://'+d.hostname+'.local/'},
        'Se entro circa 30 secondi la connessione non riesce, la rete "'+apName+'" torna disponibile: ricollegati e questa pagina ti dirà cosa non ha funzionato.']);
      return;
    }
    go.disabled=false;mark(r.field||null);show('err',[r.error||'Errore '+r._code]);
  }).catch(function(){go.disabled=false;show('err',['Dispositivo non raggiungibile.'])});
});
})();
</script>
</body>
</html>
)HTML";

} // namespace airmonitor::provisioning
