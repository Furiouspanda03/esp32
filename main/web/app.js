/* ── Tab navigation ─────────────────────────────────────────────────── */
const TAB_TITLES = { wifi:'WiFi Scanner', netscan:'Net Scan', portscan:'Port Scanner', sniffer:'Packet Sniffer' };

document.querySelectorAll('.nav-item').forEach(el => {
  el.addEventListener('click', () => {
    document.querySelectorAll('.nav-item').forEach(n => n.classList.remove('active'));
    document.querySelectorAll('.tab-content').forEach(t => t.classList.add('hidden'));
    el.classList.add('active');
    const tab = el.dataset.tab;
    document.getElementById('tab-' + tab).classList.remove('hidden');
    document.getElementById('tabTitle').textContent = TAB_TITLES[tab] || tab;
  });
});

function setStatus(msg, color) {
  const el = document.getElementById('statusText');
  el.textContent = msg;
  el.style.color = color || 'var(--muted)';
}

/* ── Logout ──────────────────────────────────────────────────────────── */
async function logout() {
  await fetch('/api/logout', { method: 'POST' });
  window.location.href = '/';
}

/* ── WiFi scan ───────────────────────────────────────────────────────── */
const AUTH_COLORS = { OPEN:'badge-red', WEP:'badge-yellow', WPA:'badge-yellow', 'WPA2':'badge-green', 'WPA/2':'badge-green', WPA3:'badge-green' };

function rssiBar(rssi) {
  const pct = Math.max(0, Math.min(100, ((rssi + 100) * 2)));
  const color = rssi > -60 ? 'var(--accent)' : rssi > -75 ? 'var(--warn)' : 'var(--danger)';
  return `<span class="rssi-bar"><span style="width:${pct}%;background:${color}"></span></span> ${rssi}dBm`;
}

async function wifiScan() {
  const spinner = document.getElementById('wifiSpinner');
  spinner.classList.remove('hidden');
  setStatus('Scanning WiFi…', 'var(--accent2)');
  try {
    const res = await fetch('/api/wifi/scan');
    const data = await res.json();
    const tbody = document.getElementById('wifiBody');
    document.getElementById('wifiCount').textContent = data.count + ' networks';
    if (!data.networks || data.networks.length === 0) {
      tbody.innerHTML = '<tr><td colspan="5" style="color:var(--muted);text-align:center">No networks found</td></tr>';
      return;
    }
    const sorted = data.networks.sort((a, b) => b.rssi - a.rssi);
    tbody.innerHTML = sorted.map(ap => `
      <tr>
        <td>${escHtml(ap.ssid || '<hidden>')}</td>
        <td style="font-family:monospace;font-size:.75rem">${ap.bssid}</td>
        <td>${rssiBar(ap.rssi)}</td>
        <td>${ap.channel}</td>
        <td><span class="badge ${AUTH_COLORS[ap.auth]||'badge-blue'}">${ap.auth}</span></td>
      </tr>`).join('');
    setStatus('Scan complete – ' + data.count + ' APs', 'var(--accent)');
  } catch(e) {
    setStatus('Scan failed', 'var(--danger)');
  } finally {
    spinner.classList.add('hidden');
  }
}

/* ── Net scan ────────────────────────────────────────────────────────── */
async function netScan() {
  const spinner = document.getElementById('netSpinner');
  spinner.classList.remove('hidden');
  document.getElementById('netProgress').classList.remove('hidden');
  setStatus('Sweeping subnet…', 'var(--accent2)');

  await fetch('/api/netscan/start', { method: 'POST' });
  pollNetResults();
}

let netPollTimer = null;
function pollNetResults() {
  clearTimeout(netPollTimer);
  netPollTimer = setTimeout(async () => {
    try {
      const res = await fetch('/api/netscan/results');
      const data = await res.json();
      const tbody = document.getElementById('netBody');
      if (data.hosts && data.hosts.length > 0) {
        tbody.innerHTML = data.hosts.map(h => `
          <tr>
            <td style="font-family:monospace">${h.ip}</td>
            <td>${escHtml(h.hostname)}</td>
            <td>
              <button class="btn btn-ghost btn-sm" onclick="fillPortScan('${h.ip}')">Port Scan</button>
            </td>
          </tr>`).join('');
      }
      document.getElementById('netStatus').textContent = data.count + ' hosts found';
      document.getElementById('netPbar').style.width = data.running ? '60%' : '100%';
      if (data.running) {
        pollNetResults();
      } else {
        document.getElementById('netSpinner').classList.add('hidden');
        document.getElementById('netPbar').style.width = '100%';
        setStatus('Sweep done – ' + data.count + ' hosts', 'var(--accent)');
      }
    } catch(e) { /* retry */ pollNetResults(); }
  }, 2000);
}

function fillPortScan(ip) {
  document.querySelector('[data-tab="portscan"]').click();
  document.getElementById('portScanIP').value = ip;
}

/* ── Port scan ───────────────────────────────────────────────────────── */
const PORT_SERVICES = {
  21:'FTP', 22:'SSH', 23:'Telnet', 25:'SMTP', 53:'DNS', 80:'HTTP',
  110:'POP3', 123:'NTP', 135:'RPC', 139:'NetBIOS', 143:'IMAP',
  443:'HTTPS', 445:'SMB', 3306:'MySQL', 3389:'RDP', 5900:'VNC',
  8080:'HTTP-Alt', 8443:'HTTPS-Alt'
};

async function portScan() {
  const ip = document.getElementById('portScanIP').value.trim();
  if (!ip) return;
  const spinner = document.getElementById('portSpinner');
  spinner.classList.remove('hidden');
  document.getElementById('portOpenSummary').classList.add('hidden');
  setStatus('Port scanning ' + ip + '…', 'var(--accent2)');

  await fetch('/api/portscan', {
    method: 'POST',
    headers: {'Content-Type':'application/json'},
    body: JSON.stringify({ ip })
  });

  pollPortResults();
}

let portPollTimer = null;
function pollPortResults() {
  clearTimeout(portPollTimer);
  portPollTimer = setTimeout(async () => {
    const res = await fetch('/api/portscan/results');
    const data = await res.json();
    if (data.ports && data.ports.length > 0) {
      const tbody = document.getElementById('portBody');
      tbody.innerHTML = data.ports.map(p => `
        <tr>
          <td style="font-family:monospace">${p.port}</td>
          <td><span class="badge ${p.open?'badge-green':'badge-red'}">${p.open?'OPEN':'CLOSED'}</span></td>
          <td style="color:var(--muted)">${PORT_SERVICES[p.port]||'—'}</td>
        </tr>`).join('');
    }
    if (data.running) {
      document.getElementById('portStatus').textContent = 'Scanning…';
      pollPortResults();
    } else {
      document.getElementById('portSpinner').classList.add('hidden');
      const open = data.open_ports || [];
      const summary = document.getElementById('portOpenSummary');
      if (open.length > 0) {
        summary.textContent = '⚠ Open ports: ' + open.join(', ');
        summary.classList.remove('hidden');
      }
      document.getElementById('portStatus').textContent = open.length + ' open ports';
      setStatus('Port scan done', 'var(--accent)');
    }
  }, 1500);
}

/* ── Packet sniffer ──────────────────────────────────────────────────── */
let sniffPollTimer = null;
let sniffing = false;

const FRAME_TYPES = { 0x0000:'Mgmt-AssocReq', 0x0010:'Mgmt-AssocResp', 0x0080:'Beacon',
  0x0050:'Probe-Req', 0x0060:'Probe-Resp', 0x00b0:'Auth', 0x00c0:'Deauth',
  0x0200:'Data', 0x0800:'Data-NULL', 0x00A0:'Disassoc' };

function frameTypeName(type) {
  return FRAME_TYPES[type & 0x00FC] || '0x' + type.toString(16).padStart(4,'0');
}

async function snifferStart() {
  const ch = document.getElementById('sniffCh').value;
  await fetch('/api/sniffer/start', {
    method:'POST', headers:{'Content-Type':'application/json'},
    body: JSON.stringify({ channel: parseInt(ch) })
  });
  sniffing = true;
  document.getElementById('sniffStartBtn').disabled = true;
  document.getElementById('sniffStopBtn').disabled = false;
  setStatus('Sniffing ch' + ch + '…', 'var(--accent2)');
  pollPackets();
}

async function snifferStop() {
  clearTimeout(sniffPollTimer);
  await fetch('/api/sniffer/stop', { method:'POST' });
  sniffing = false;
  document.getElementById('sniffStartBtn').disabled = false;
  document.getElementById('sniffStopBtn').disabled = true;
  setStatus('Sniffer stopped', 'var(--muted)');
}

function pollPackets() {
  clearTimeout(sniffPollTimer);
  if (!sniffing) return;
  sniffPollTimer = setTimeout(async () => {
    try {
      const res = await fetch('/api/sniffer/packets');
      const data = await res.json();
      document.getElementById('pktCount').textContent = data.total + ' pkts';
      if (data.packets && data.packets.length > 0) {
        const tbody = document.getElementById('pktBody');
        tbody.innerHTML = data.packets.slice(-50).reverse().map(p => {
          const t = new Date(p.ts);
          const ts = t.getMinutes().toString().padStart(2,'0') + ':' + t.getSeconds().toString().padStart(2,'0');
          const beacon = (p.type & 0xFC) === 0x80;
          const deauth = (p.type & 0xFC) === 0xC0;
          const rowClass = deauth ? 'style="color:var(--danger)"' : '';
          return `<tr ${rowClass}>
            <td style="font-family:monospace;font-size:.7rem">${p.src}</td>
            <td style="font-family:monospace;font-size:.7rem">${p.dst}</td>
            <td>${p.channel}</td>
            <td>${p.rssi}</td>
            <td><span class="badge ${deauth?'badge-red':beacon?'badge-blue':'badge-yellow'}">${frameTypeName(p.type)}</span></td>
            <td style="color:var(--muted)">${ts}</td>
          </tr>`;
        }).join('');
      }
    } catch(e) {}
    pollPackets();
  }, 800);
}

/* ── Utilities ───────────────────────────────────────────────────────── */
function escHtml(s) {
  return s.replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;');
}
