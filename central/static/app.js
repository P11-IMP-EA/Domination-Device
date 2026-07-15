const $ = (selector) => document.querySelector(selector);
let state = null;
let socket;

const teamName = (team) => team === 1 ? 'AMARILLO' : team === 2 ? 'ROSA' : 'NEUTRAL';
const teamClass = (team) => team === 1 ? 'yellow' : team === 2 ? 'pink' : '';
const fmt = (ms) => {
  const seconds = Math.max(0, Math.floor(ms / 1000));
  return `${String(Math.floor(seconds / 60)).padStart(2,'0')}:${String(seconds % 60).padStart(2,'0')}`;
};
const matchLabels = ['EN ESPERA','ACTIVA','PAUSADA','FINALIZADA'];

function toast(message, error=false) {
  const node = $('#toast'); node.textContent = message; node.className = `toast show ${error ? 'error' : ''}`;
  clearTimeout(node.timer); node.timer = setTimeout(() => node.className = 'toast', 3200);
}

async function api(path, options={}) {
  const response = await fetch(path, {headers:{'Content-Type':'application/json'}, ...options});
  if (!response.ok) {
    const body = await response.json().catch(() => ({}));
    throw new Error(body.detail || `Error ${response.status}`);
  }
  return response.json();
}

function render(next) {
  state = next;
  const config = state.config;
  $('#yellow-name').textContent = config.yellow_name;
  $('#pink-name').textContent = config.pink_name;
  $('#yellow-points').textContent = state.result.yellow_points;
  $('#pink-points').textContent = state.result.pink_points;
  $('#yellow-total').textContent = `${fmt(state.result.yellow_ms)} control total`;
  $('#pink-total').textContent = `${fmt(state.result.pink_ms)} control total`;
  $('#match-state').textContent = matchLabels[state.match_state] || 'DESCONOCIDA';
  const elapsed = Math.max(0, ...state.towers.map(t => t.match_elapsed_ms));
  $('#match-clock').textContent = fmt(config.match_duration_ms - elapsed);
  const gateway = state.gateway.connected;
  const simulated = state.gateway.name === 'simulator';
  $('#simulator-panel').hidden = !simulated;
  $('#connection-dot').className = `dot ${gateway ? 'online' : 'offline'}`;
  $('#connection-label').textContent = gateway ? `Pasarela ${state.gateway.name}` : 'Pasarela desconectada';
  const winner = state.result.winner;
  $('#winner-label').textContent = state.match_state === 3 ? (winner ? `GANADOR: ${winner === 1 ? config.yellow_name : config.pink_name}` : 'EMPATE') : 'Partida preparada para 2 torres';
  $('#tower-grid').innerHTML = state.towers.map(towerCard).join('');
  document.querySelectorAll('[data-correct]').forEach(button => button.addEventListener('click', () => openCorrection(Number(button.dataset.correct))));
  document.querySelectorAll('[data-sim-capture]').forEach(button => button.addEventListener('click', () => simulateCapture(Number(button.dataset.tower), button.dataset.simCapture)));
  document.querySelectorAll('[data-sim-release]').forEach(button => button.addEventListener('click', () => setSimButtons(Number(button.dataset.tower), false, false)));
  document.querySelectorAll('[data-sim-link]').forEach(button => button.addEventListener('click', () => setSimLink(Number(button.dataset.tower), button.dataset.online !== 'true')));
}

function towerCard(tower) {
  const winner = tower.point_winner ? `<strong> · ADJUDICADA ${teamName(tower.point_winner)}</strong>` : '';
  const captureColor = tower.capturing_team === 1 ? 'var(--yellow)' : 'var(--pink)';
  const simulation = state.gateway.name === 'simulator' ? `<div class="sim-controls">
    <button class="sim-yellow" data-sim-capture="yellow" data-tower="${tower.tower_id}">Capturar amarillo</button>
    <button class="sim-pink" data-sim-capture="pink" data-tower="${tower.tower_id}">Capturar rosa</button>
    <button data-sim-release data-tower="${tower.tower_id}">Soltar</button>
    <button class="sim-link" data-sim-link data-online="${tower.online}" data-tower="${tower.tower_id}">${tower.online ? 'Cortar enlace' : 'Restaurar enlace'}</button>
  </div>` : '';
  return `<article class="tower-card">
    <div class="tower-head"><h3>TORRE ${tower.label}</h3><span class="tower-status"><i class="dot ${tower.online ? 'online' : 'offline'}"></i>${tower.online ? 'EN LÍNEA' : 'SIN ENLACE'}</span></div>
    <div class="tower-owner ${teamClass(tower.owner)}">${tower.secured ? 'ASEGURADA' : 'CONTROL'} · ${teamName(tower.owner)}</div>
    <div class="capture"><span style="width:${tower.capture_permille/10}%;background:${captureColor}"></span></div>
    <div class="tower-times"><div class="tower-time yellow"><span>AMARILLO</span><strong>${fmt(tower.yellow_ms)}</strong></div><div class="tower-time pink"><span>ROSA</span><strong>${fmt(tower.pink_ms)}</strong></div></div>
    <div class="tower-foot">RSSI ${tower.rssi || '—'} dBm ${winner}<button data-correct="${tower.tower_id}">Corregir</button></div>${simulation}
  </article>`;
}

async function setSimButtons(tower, yellow, pink) {
  try { render(await api(`/api/simulator/towers/${tower}/buttons`, {method:'POST',body:JSON.stringify({yellow,pink})})); }
  catch(error) { toast(error.message,true); }
}

async function simulateCapture(tower, team) {
  try {
    await api(`/api/simulator/towers/${tower}/buttons`, {method:'POST',body:JSON.stringify({yellow:team==='yellow',pink:team==='pink'})});
    await api('/api/simulator/advance', {method:'POST',body:JSON.stringify({milliseconds:state.config.capture_ms})});
    render(await api(`/api/simulator/towers/${tower}/buttons`, {method:'POST',body:JSON.stringify({yellow:false,pink:false})}));
    toast(`Captura ${team === 'yellow' ? 'amarilla' : 'rosa'} simulada en torre ${String.fromCharCode(65+tower)}`);
  } catch(error) { toast(error.message,true); }
}

async function setSimLink(tower, online) {
  try { render(await api(`/api/simulator/towers/${tower}/link`, {method:'POST',body:JSON.stringify({online})})); toast(online ? 'Enlace restaurado' : 'Enlace interrumpido'); }
  catch(error) { toast(error.message,true); }
}

function connectSocket() {
  const scheme = location.protocol === 'https:' ? 'wss' : 'ws';
  socket = new WebSocket(`${scheme}://${location.host}/ws`);
  socket.onmessage = event => render(JSON.parse(event.data));
  socket.onclose = () => setTimeout(connectSocket, 1200);
  socket.onerror = () => socket.close();
}

document.querySelectorAll('[data-action]').forEach(button => button.addEventListener('click', async () => {
  const action = button.dataset.action;
  if ((action === 'finish' || action === 'reset') && !confirm(`¿Confirmás ${action === 'finish' ? 'finalizar' : 'reiniciar'} la partida?`)) return;
  button.disabled = true;
  try { render(await api(`/api/session/${action}`, {method:'POST',body:JSON.stringify({actor:'operator',reason:''})})); toast('Orden confirmada por todas las torres'); }
  catch (error) { toast(error.message,true); }
  finally { button.disabled = false; }
}));

$('#gateway-button').onclick = () => $('#gateway-dialog').showModal();
$('#gateway-form').onsubmit = async event => {
  event.preventDefault();
  try { render(await api('/api/gateway',{method:'POST',body:JSON.stringify({mode:'serial',port:$('#serial-port').value})})); $('#gateway-dialog').close(); toast('Pasarela conectada'); }
  catch(error) { toast(error.message,true); }
};
$('#simulator-button').onclick = async () => {
  try { render(await api('/api/gateway',{method:'POST',body:JSON.stringify({mode:'simulator'})})); $('#gateway-dialog').close(); toast('Simulador conectado'); }
  catch(error) { toast(error.message,true); }
};

document.querySelectorAll('[data-sim-advance]').forEach(button => button.addEventListener('click', async () => {
  try { render(await api('/api/simulator/advance',{method:'POST',body:JSON.stringify({milliseconds:Number(button.dataset.simAdvance)})})); }
  catch(error) { toast(error.message,true); }
}));

$('#config-button').onclick = () => {
  const config = state.config;
  $('#config-yellow').value = config.yellow_name; $('#config-pink').value = config.pink_name;
  $('#config-capture').value = config.capture_ms/1000; $('#config-point').value = config.point_win_ms/60000; $('#config-match').value = config.match_duration_ms/60000;
  $('#tower-a').checked = Boolean(config.active_tower_mask & 1); $('#tower-b').checked = Boolean(config.active_tower_mask & 2);
  $('#config-dialog').showModal();
};
$('#config-form').onsubmit = async event => {
  event.preventDefault();
  const towers = [$('#tower-a'),$('#tower-b')].filter(input=>input.checked).map(input=>Number(input.value));
  try {
    render(await api('/api/config',{method:'POST',body:JSON.stringify({yellow_name:$('#config-yellow').value,pink_name:$('#config-pink').value,capture_seconds:Number($('#config-capture').value),point_minutes:Number($('#config-point').value),match_minutes:Number($('#config-match').value),active_towers:towers})}));
    $('#config-dialog').close(); toast('Configuración guardada');
  } catch(error) { toast(error.message,true); }
};

function openCorrection(id) {
  const tower = state.towers.find(item => item.tower_id === id);
  $('#correction-title').textContent = `Corregir torre ${tower.label}`; $('#correction-tower').value = id;
  $('#correction-owner').value = tower.owner === 1 ? 'yellow' : tower.owner === 2 ? 'pink' : 'neutral';
  $('#correction-yellow').value = Math.floor(tower.yellow_ms/1000); $('#correction-pink').value = Math.floor(tower.pink_ms/1000);
  $('#correction-reason').value = ''; $('#correction-confirmed').checked = false; $('#correction-dialog').showModal();
}
$('#correction-form').onsubmit = async event => {
  event.preventDefault();
  const id = Number($('#correction-tower').value);
  try {
    render(await api(`/api/towers/${id}/correct`,{method:'POST',body:JSON.stringify({actor:'operator',reason:$('#correction-reason').value,confirmed:$('#correction-confirmed').checked,owner:$('#correction-owner').value,yellow_ms:Number($('#correction-yellow').value)*1000,pink_ms:Number($('#correction-pink').value)*1000})}));
    $('#correction-dialog').close(); toast('Corrección confirmada y auditada');
  } catch(error) { toast(error.message,true); }
};

fetch('/api/state').then(response=>response.json()).then(render).then(connectSocket).catch(error=>toast(error.message,true));
