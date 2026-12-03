#ifndef DASHBOARD_H
#define DASHBOARD_H

#include <pgmspace.h>

// ====================================================================================================
// EMBEDDED WEB DASHBOARD (HTML5 + MODERN DARK CSS + AUTO-REFRESH JAVASCRIPT IN PROGMEM)
// ====================================================================================================

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Smart Bus Transit Monitor</title>
  <style>
    :root {
      --bg: #090d16;
      --card-bg: #131b2e;
      --card-hover: #18223a;
      --text-main: #f8fafc;
      --text-sub: #94a3b8;
      --accent: #38bdf8;
      --green: #22c55e;
      --yellow: #eab308;
      --orange: #f97316;
      --red: #ef4444;
      --border: #22304d;
    }
    * { box-sizing: border-box; margin: 0; padding: 0; font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Oxygen, Ubuntu, Cantarell, sans-serif; }
    body { background: var(--bg); color: var(--text-main); padding: 16px; min-height: 100vh; line-height: 1.5; }
    .container { max-width: 960px; margin: 0 auto; }
    
    /* Header */
    header { display: flex; justify-content: space-between; align-items: center; padding-bottom: 16px; border-bottom: 1px solid var(--border); margin-bottom: 20px; flex-wrap: wrap; gap: 12px; }
    .title-group h1 { font-size: 1.45rem; color: var(--accent); font-weight: 700; letter-spacing: -0.02em; }
    .title-group p { font-size: 0.82rem; color: var(--text-sub); }
    
    .badge { padding: 6px 14px; border-radius: 9999px; font-size: 0.78rem; font-weight: 700; text-transform: uppercase; letter-spacing: 0.06em; display: inline-flex; align-items: center; gap: 6px; }
    .badge-ok { background: rgba(34,197,94,0.15); color: var(--green); border: 1px solid var(--green); }
    .badge-alert { background: rgba(239,68,68,0.2); color: var(--red); border: 1px solid var(--red); animation: pulse 1s infinite; }
    @keyframes pulse { 0%, 100% { opacity: 1; transform: scale(1); } 50% { opacity: 0.6; transform: scale(1.02); } }

    /* Grid Layout */
    .grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(280px, 1fr)); gap: 16px; margin-bottom: 20px; }
    .card { background: var(--card-bg); border: 1px solid var(--border); border-radius: 14px; padding: 20px; box-shadow: 0 4px 12px rgba(0,0,0,0.35); transition: border-color 0.2s; }
    .card:hover { border-color: #3b507a; }
    .card-title { font-size: 0.8rem; color: var(--text-sub); text-transform: uppercase; margin-bottom: 10px; font-weight: 600; letter-spacing: 0.05em; display: flex; justify-content: space-between; }
    .card-value { font-size: 2.3rem; font-weight: 800; color: #fff; }
    .card-sub { font-size: 0.85rem; color: var(--text-sub); margin-top: 8px; }

    /* Progress bar */
    .progress-bar-bg { width: 100%; height: 16px; background: #1e293b; border-radius: 8px; overflow: hidden; margin-top: 14px; border: 1px solid #334155; }
    .progress-fill { height: 100%; width: 0%; transition: width 0.4s ease, background-color 0.4s ease; border-radius: 8px; }

    /* Status Pills */
    .status-pill { display: inline-block; padding: 4px 10px; border-radius: 6px; font-size: 0.8rem; font-weight: 700; }
    .pill-green { background: rgba(34,197,94,0.18); color: #4ade80; border: 1px solid rgba(74,222,128,0.3); }
    .pill-red { background: rgba(239,68,68,0.18); color: #f87171; border: 1px solid rgba(248,113,113,0.3); }
    .pill-yellow { background: rgba(234,179,8,0.18); color: #facc15; border: 1px solid rgba(250,204,21,0.3); }
    .pill-orange { background: rgba(249,115,22,0.18); color: #fb923c; border: 1px solid rgba(251,146,60,0.3); }
    .pill-blue { background: rgba(56,189,248,0.18); color: #7dd3fc; border: 1px solid rgba(125,211,252,0.3); }

    /* 3-Sensor Visual Cluster */
    .sensor-cluster { display: grid; grid-template-columns: repeat(3, 1fr); gap: 8px; margin-top: 12px; }
    .sensor-box { background: #0c1322; border: 1px solid var(--border); border-radius: 8px; padding: 10px 8px; text-align: center; }
    .sensor-box-title { font-size: 0.72rem; color: var(--text-sub); text-transform: uppercase; font-weight: 700; }
    .sensor-box-val { font-size: 1.25rem; font-weight: 800; margin: 4px 0; color: #fff; }

    /* Directional D-Pad Controls */
    .dpad-container { display: flex; justify-content: center; align-items: center; margin: 14px 0; }
    .dpad-grid { display: grid; grid-template-columns: 85px 85px 85px; grid-template-rows: 55px 55px 55px; gap: 8px; justify-content: center; }
    .dpad-btn { display: flex; flex-direction: column; justify-content: center; align-items: center; font-size: 0.82rem; font-weight: 700; padding: 6px; height: 100%; border-radius: 10px; cursor: pointer; user-select: none; }
    .dpad-btn:active { transform: scale(0.95); }

    /* Physical LED Indicators */
    .led-dot { width: 16px; height: 16px; border-radius: 50%; margin: 0 auto; border: 2px solid rgba(255,255,255,0.2); transition: all 0.25s ease; }
    .led-dot.led-on { background-color: var(--led-color); box-shadow: 0 0 10px var(--led-color), 0 0 18px var(--led-color); border-color: #fff; }
    .led-dot.led-off { background-color: #1e293b; opacity: 0.35; }

    /* Control Buttons */
    .btn-grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(140px, 1fr)); gap: 10px; margin-top: 14px; }
    button { background: #1e293b; color: var(--text-main); border: 1px solid #334155; padding: 12px 14px; border-radius: 8px; font-size: 0.9rem; font-weight: 600; cursor: pointer; transition: all 0.2s; }
    button:hover { background: #334155; border-color: #475569; }
    button:active { transform: scale(0.97); }
    .btn-primary { background: #0284c7; border-color: #0369a1; }
    .btn-primary:hover { background: #0369a1; }
    .btn-warning { background: #d97706; border-color: #b45309; }
    .btn-warning:hover { background: #b45309; }
    .btn-danger { background: #dc2626; border-color: #b91c1c; }
    .btn-danger:hover { background: #b91c1c; }
    .btn-success { background: #16a34a; border-color: #15803d; }
    .btn-success:hover { background: #15803d; }

    /* Inputs */
    .input-group { display: flex; gap: 8px; margin-top: 10px; }
    input[type="number"] { background: #090d16; border: 1px solid var(--border); color: #fff; padding: 8px 12px; border-radius: 6px; font-size: 1rem; width: 110px; }

    a.map-link { color: var(--accent); text-decoration: none; font-weight: 600; }
    a.map-link:hover { text-decoration: underline; }
    .stat-row { display: flex; justify-content: space-between; align-items: center; margin-top: 10px; font-size: 0.92rem; }
    footer { text-align: center; color: var(--text-sub); font-size: 0.76rem; margin-top: 26px; padding-top: 14px; border-top: 1px solid var(--border); }
  </style>
</head>
<body>
  <div class="container">
    <header>
      <div class="title-group">
        <h1>Smart Bus Transit & Safety Monitor</h1>
        <p>Center Obstacle Avoidance &bull; Step Load Cell Safety &bull; Cloud Gateway</p>
      </div>
      <div id="statusBadge" class="badge badge-ok">SYSTEM NORMAL</div>
    </header>

    <!-- Top Grid: Occupancy, Door Safety, Weight Cross-Check -->
    <div class="grid">
      <!-- Card 1: Occupancy -->
      <div class="card">
        <div class="card-title">Live Occupancy Status <span>PROX-IR</span></div>
        <div class="card-value"><span id="passCount">0</span> <span style="font-size:1.4rem; color:var(--text-sub); font-weight:400;">/ <span id="maxCap">10</span></span></div>
        <div class="progress-bar-bg">
          <div id="occBar" class="progress-fill"></div>
        </div>
        <div class="stat-row" style="margin-top:12px;">
          <span>Occupancy: <strong id="occPercent">0%</strong></span>
          <span id="occStatusText" class="status-pill pill-green">AVAILABLE</span>
        </div>
      </div>

      <!-- Card 2: Door Safety -->
      <div class="card">
        <div class="card-title">Intelligent Door Safety <span>DOOR FSM</span></div>
        <div class="stat-row">
          <span style="color:var(--text-sub);">Pneumatic Door:</span>
          <span id="doorBadge" class="status-pill pill-blue">CLOSED</span>
        </div>
        <div class="stat-row">
          <span style="color:var(--text-sub);">Doorway Corridor:</span>
          <span id="stepBadge" class="status-pill pill-green">CLEAR</span>
        </div>
        <div class="stat-row">
          <span style="color:var(--text-sub);">Emergency Interlock:</span>
          <span id="emgBadge" class="status-pill pill-green">NORMAL</span>
        </div>
        <div class="card-sub" style="font-size:0.8rem; margin-top:12px;">Vehicle drive is safety-locked while passenger door is open.</div>

        <!-- Physical LED Indicators -->
        <div style="margin-top:14px; border-top:1px solid var(--border); padding-top:10px;">
          <div style="font-size:0.75rem; text-transform:uppercase; letter-spacing:0.05em; color:var(--text-sub); margin-bottom:8px;">Hardware LED Indicators:</div>
          <div style="display:flex; justify-content:space-around; align-items:center; text-align:center;">
            <div>
              <div id="ledGreenDot" class="led-dot led-off" style="--led-color:#22c55e;"></div>
              <div style="font-size:0.68rem; color:var(--text-sub); margin-top:4px;">DOOR OPEN<br><span style="color:#22c55e; font-weight:bold;">GREEN (D13)</span></div>
            </div>
            <div>
              <div id="ledYellowDot" class="led-dot led-off" style="--led-color:#eab308;"></div>
              <div style="font-size:0.68rem; color:var(--text-sub); margin-top:4px;">DOOR CLOSED<br><span style="color:#eab308; font-weight:bold;">YELLOW (D12)</span></div>
            </div>
            <div>
              <div id="ledRedDot" class="led-dot led-off" style="--led-color:#ef4444;"></div>
              <div style="font-size:0.68rem; color:var(--text-sub); margin-top:4px;">BUS FULL<br><span style="color:#ef4444; font-weight:bold;">RED (D2)</span></div>
            </div>
          </div>
        </div>
      </div>

      <!-- Card 3: Weight & Sensor Cross-Check -->
      <div class="card">
        <div class="card-title">Platform Weight Verification <span>HX711</span></div>
        <div class="card-value"><span id="totalWeight">0.0</span> <span style="font-size:1.1rem; color:var(--text-sub);">kg</span></div>
        <div class="stat-row">
          <span style="color:var(--text-sub);">Sensor Agreement:</span>
          <span id="crossCheckBadge" class="status-pill pill-green">MATCHED</span>
        </div>
        <div class="stat-row">
          <span style="color:var(--text-sub);">Calibration Factor:</span>
          <strong id="calFactorTxt" style="font-family:monospace; color:var(--text);">--</strong>
        </div>
        <div class="stat-row">
          <span style="color:var(--text-sub);">Last Gate Event:</span>
          <strong id="lastEventTxt" style="color:var(--accent);">NONE</strong>
        </div>
      </div>
    </div>

    <!-- Middle Grid: Center Obstacle Sensor & Telemetry -->
    <div class="grid">
      <!-- Card 4: Single Center Obstacle Detection & Motor Safety -->
      <div class="card">
        <div class="card-title">Center Obstacle & Safety <span>HC-SR04</span></div>
        <div class="card-value"><span id="usObstacle">--</span> <span style="font-size:1.1rem; color:var(--text-sub);">cm</span></div>
        
        <div class="stat-row" style="margin-top:12px;">
          <span style="color:var(--text-sub);">Obstacle Proximity:</span>
          <span id="obstacleBadge" class="status-pill pill-green">CLEAR (>20 cm)</span>
        </div>
        <div class="stat-row">
          <span style="color:var(--text-sub);">Step Load Cell:</span>
          <span id="stepLockBadge" class="status-pill pill-green">STEP CLEAR</span>
        </div>
        <div class="stat-row">
          <span style="color:var(--text-sub);">Motion Status:</span>
          <strong id="avoidStatus" style="color:var(--accent);">IDLE</strong>
        </div>
      </div>

      <!-- Card 5: Mobile Bluetooth & Live GPS -->
      <div class="card">
        <div class="card-title">GPS Tracker & Cloud Gateway <span>BT + IOT</span></div>
        <div class="stat-row">
          <span style="color:var(--text-sub);">Phone GPS:</span>
          <span id="gpsCoords" style="font-family:monospace; font-weight:700;">12.9716, 77.5946</span>
        </div>
        <div style="margin-top:10px;">
          <a id="mapsLink" class="map-link" href="#" target="_blank">View Live Coordinates on Google Maps &rarr;</a>
        </div>
        <div class="stat-row" style="margin-top:12px; font-size:0.82rem; color:var(--text-sub);">
          <span>Hotspot WiFi: <strong id="wifiStaStatus" style="color:#fff;">CONNECTING...</strong></span>
          <span>ThingSpeak: <strong id="cloudStatus" style="color:#fff;">ACTIVE (20s)</strong></span>
        </div>
      </div>
    </div>

    <!-- VEHICLE MOTOR DRIVE & DIRECTION CONTROLS (D-PAD) -->
    <div class="card" style="margin-bottom: 20px;">
      <div class="card-title">Vehicle Drive & Direction Controls <span>REMOTE MOTOR PAD</span></div>
      
      <div class="dpad-container">
        <div class="dpad-grid">
          <div></div>
          <button class="btn-primary dpad-btn" onclick="sendCmd('/api/drive_forward')">&#9650;<br>FORWARD</button>
          <div></div>
          
          <button class="btn-primary dpad-btn" onclick="sendCmd('/api/drive_left')">&#9664;<br>LEFT</button>
          <button class="btn-danger dpad-btn" onclick="sendCmd('/api/drive_stop')">&#9632;<br>STOP</button>
          <button class="btn-primary dpad-btn" onclick="sendCmd('/api/drive_right')">&#9654;<br>RIGHT</button>
          
          <div></div>
          <button class="btn-primary dpad-btn" onclick="sendCmd('/api/drive_backward')">&#9660;<br>REVERSE</button>
          <div></div>
        </div>
      </div>

      <div style="display:flex; justify-content:space-between; align-items:center; margin-top:12px; border-top:1px solid var(--border); padding-top:14px; flex-wrap:wrap; gap:10px;">
        <div>
          <span>Autonomous Drive: <strong id="autoModeTxt" style="color:var(--accent);">MANUAL</strong></span>
          <div style="font-size:0.75rem; color:var(--text-sub);">Stops automatically if obstacle &le; 20cm or load cell triggers</div>
        </div>
        <button id="btnToggleAvoid" class="btn-success" onclick="sendCmd('/api/toggle_avoid')">Start Auto-Drive</button>
      </div>

      <div id="hazardBanner" style="display:none; background:rgba(239,68,68,0.2); border:1px solid var(--red); color:var(--red); padding:10px 14px; border-radius:8px; margin-top:12px; font-weight:700; font-size:0.85rem; text-align:center;">
        &#9888; SAFETY HAZARD LOCK: Step Occupied or Obstacle Detected! Motors Stopped!
      </div>
    </div>

    <!-- Driver Control Panel Card -->
    <div class="card">
      <div class="card-title">Door & Maintenance Controls</div>
      <div class="btn-grid">
        <button class="btn-primary" onclick="sendCmd('/api/door_open')">Open Door</button>
        <button class="btn-primary" onclick="sendCmd('/api/door_close')">Close Door</button>
        <button class="btn-danger" onclick="sendCmd('/api/emergency')">Emergency Toggle</button>
        <button class="btn-warning" onclick="sendCmd('/api/tare')">Tare Scale (0 kg)</button>
        <button class="btn-primary" style="background:#0284c7;" onclick="calibrateScale()">Calibrate Scale</button>
        <button onclick="sendCmd('/api/reset_count')">Reset Counter</button>
      </div>

      <div style="margin-top: 18px; border-top: 1px solid var(--border); padding-top: 14px; display:flex; align-items:center; gap:14px; flex-wrap:wrap;">
        <span style="font-size:0.9rem; color:var(--text-sub);">Configurable Maximum Bus Capacity:</span>
        <div class="input-group">
          <input type="number" id="inputMaxCap" min="1" max="100" value="10">
          <button class="btn-success" onclick="updateCapacity()">Save</button>
        </div>
      </div>
    </div>

    <footer>
      IoT Smart Public Transport System &bull; Center Obstacle Collision Avoidance &bull; Remote Drive Enabled
    </footer>
  </div>

  <script>
    async function fetchData() {
      try {
        const res = await fetch('/data');
        if (!res.ok) return;
        const d = await res.json();

        // 1. Occupancy & Passenger Count
        document.getElementById('passCount').innerText = d.count;
        document.getElementById('maxCap').innerText = d.maxCap;
        document.getElementById('occPercent').innerText = d.percent + '%';
        
        const bar = document.getElementById('occBar');
        bar.style.width = Math.min(d.percent, 100) + '%';
        
        const statusTxt = document.getElementById('occStatusText');
        const badge = document.getElementById('statusBadge');

        if (d.percent < 60) {
          bar.style.backgroundColor = 'var(--green)';
          statusTxt.className = 'status-pill pill-green';
          statusTxt.innerText = 'AVAILABLE';
        } else if (d.percent < 90) {
          bar.style.backgroundColor = 'var(--yellow)';
          statusTxt.className = 'status-pill pill-yellow';
          statusTxt.innerText = 'FILLING';
        } else if (d.percent < 100) {
          bar.style.backgroundColor = 'var(--orange)';
          statusTxt.className = 'status-pill pill-orange';
          statusTxt.innerText = 'ALMOST FULL';
        } else {
          bar.style.backgroundColor = 'var(--red)';
          statusTxt.className = 'status-pill pill-red';
          statusTxt.innerText = 'BUS FULL';
        }

        if (d.emergency) {
          badge.className = 'badge badge-alert';
          badge.innerText = 'EMERGENCY ACTIVE';
        } else if (d.percent >= 100) {
          badge.className = 'badge badge-alert';
          badge.innerText = 'BUS FULL - RESTRICTED';
        } else {
          badge.className = 'badge badge-ok';
          badge.innerText = 'SYSTEM NORMAL';
        }

        // 2. Door Safety
        const doorBadge = document.getElementById('doorBadge');
        doorBadge.innerText = d.door;
        doorBadge.className = 'status-pill ' + (d.door === 'OPEN' ? 'pill-yellow' : (d.door === 'CLOSED' ? 'pill-blue' : 'pill-orange'));

        const stepBadge = document.getElementById('stepBadge');
        if (d.corridorBusy) {
          stepBadge.className = 'status-pill pill-red';
          stepBadge.innerText = 'OCCUPIED';
        } else {
          stepBadge.className = 'status-pill pill-green';
          stepBadge.innerText = 'CLEAR';
        }

        const emgBadge = document.getElementById('emgBadge');
        emgBadge.className = 'status-pill ' + (d.emergency ? 'pill-red' : 'pill-green');
        emgBadge.innerText = d.emergency ? 'EMERGENCY ON' : 'NORMAL';

        // Update Physical Hardware LED Indicators
        const gDot = document.getElementById('ledGreenDot');
        if (gDot) gDot.className = 'led-dot ' + (d.ledGreen ? 'led-on' : 'led-off');
        const yDot = document.getElementById('ledYellowDot');
        if (yDot) yDot.className = 'led-dot ' + (d.ledYellow ? 'led-on' : 'led-off');
        const rDot = document.getElementById('ledRedDot');
        if (rDot) rDot.className = 'led-dot ' + (d.ledRed ? 'led-on' : 'led-off');

        // 3. Weight & Verification Cross-Check
        document.getElementById('totalWeight').innerText = d.weight.toFixed(1);
        if (d.calFactor) document.getElementById('calFactorTxt').innerText = d.calFactor.toFixed(1);
        document.getElementById('lastEventTxt').innerText = d.lastEvent;
        const checkBadge = document.getElementById('crossCheckBadge');
        if (d.weightCheck) {
          checkBadge.className = 'status-pill pill-yellow';
          checkBadge.innerText = 'CHECK (Weight Mismatch)';
        } else {
          checkBadge.className = 'status-pill pill-green';
          checkBadge.innerText = 'MATCHED';
        }

        // 4. Center Obstacle Detection & Step Interlock
        const dist = (d.usObstacle !== undefined) ? d.usObstacle : d.usCenter;
        const obsVal = document.getElementById('usObstacle');
        const obsBadge = document.getElementById('obstacleBadge');
        if (obsVal && obsBadge) {
          if (dist > 300) {
            obsVal.innerText = '>300';
            obsBadge.className = 'status-pill pill-green';
            obsBadge.innerText = 'CLEAR (>20 cm)';
          } else {
            obsVal.innerText = dist.toFixed(0);
            if (dist <= 20) {
              obsBadge.className = 'status-pill pill-red';
              obsBadge.innerText = 'OBSTACLE DETECTED (STOP)';
            } else if (dist <= 50) {
              obsBadge.className = 'status-pill pill-yellow';
              obsBadge.innerText = 'APPROACHING (<50 cm)';
            } else {
              obsBadge.className = 'status-pill pill-green';
              obsBadge.innerText = 'CLEAR (>20 cm)';
            }
          }
        }

        const stepLock = document.getElementById('stepLockBadge');
        if (stepLock) {
          if (d.weight >= 0.2 || d.stepTriggered) {
            stepLock.className = 'status-pill pill-red';
            stepLock.innerText = 'LOAD TRIGGER / BUS FILL (MOTORS STOPPED)';
          } else {
            stepLock.className = 'status-pill pill-green';
            stepLock.innerText = 'STEP CLEAR';
          }
        }

        // 5. Vehicle Motion Status & Autonomy Toggle
        document.getElementById('avoidStatus').innerText = d.avoidState;
        
        const hazardEl = document.getElementById('hazardBanner');
        if (hazardEl) {
          hazardEl.style.display = (d.weight >= 0.2 || dist <= 20) ? 'block' : 'none';
        }
        
        const autoBtn = document.getElementById('btnToggleAvoid');
        const autoTxt = document.getElementById('autoModeTxt');
        if (d.avoidEnabled) {
          autoBtn.className = 'btn-danger';
          autoBtn.innerText = 'Stop Auto-Drive';
          autoTxt.innerText = 'RUNNING (Auto Avoidance ON)';
          autoTxt.style.color = 'var(--green)';
        } else {
          autoBtn.className = 'btn-success';
          autoBtn.innerText = 'Start Auto-Drive';
          autoTxt.innerText = 'MANUAL / STOPPED';
          autoTxt.style.color = 'var(--text-sub)';
        }

        // 6. GPS & Cloud
        document.getElementById('gpsCoords').innerText = d.lat + ', ' + d.lon;
        const mapsUrl = 'https://www.google.com/maps/search/?api=1&query=' + d.lat + ',' + d.lon;
        document.getElementById('mapsLink').href = mapsUrl;
        document.getElementById('wifiStaStatus').innerText = d.wifiSta ? ('CONNECTED (' + d.staIp + ')') : 'CONNECTING...';
      } catch (err) {
        console.error('Fetch error:', err);
      }
    }

    async function sendCmd(endpoint) {
      try {
        await fetch(endpoint, { method: 'POST' });
        fetchData();
      } catch (e) {
        console.error(e);
      }
    }

    async function calibrateScale() {
      const weight = prompt("LOAD CELL CALIBRATION:\n\nStep 1: Make sure the scale platform is empty and you have clicked 'Tare Scale (0 kg)'.\nStep 2: Place a KNOWN OBJECT on the scale (e.g. 500ml water bottle = 0.5 kg, or 1.0 kg).\n\nEnter the known weight (in kg) placed on the platform:", "1.0");
      if (weight && parseFloat(weight) > 0) {
        try {
          const res = await fetch('/api/calibrate?weight=' + encodeURIComponent(weight), { method: 'POST' });
          const d = await res.json();
          if (d.status === 'OK') {
            alert("Calibration Successful!\n\nNew CAL_FACTOR: " + d.factor + "\nMeasured Weight: " + d.weight + " kg\n\nTo save permanently, update DEFAULT_CAL_FACTOR in config.h to: " + d.factor);
            fetchData();
          } else {
            alert("Calibration Error: " + (d.error || "Scale not responding"));
          }
        } catch (e) {
          alert("Network or Server error: " + e);
        }
      }
    }

    async function updateCapacity() {
      const val = document.getElementById('inputMaxCap').value;
      if (val > 0) {
        await fetch('/api/set_capacity?val=' + encodeURIComponent(val), { method: 'POST' });
        fetchData();
      }
    }

    setInterval(fetchData, 1000);
    window.onload = fetchData;
  </script>
</body>
</html>
)rawliteral";

#endif // DASHBOARD_H
