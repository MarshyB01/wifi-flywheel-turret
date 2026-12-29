#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include "esp_task_wdt.h"

// ======================================================
// HARDWARE
// ======================================================
Adafruit_PWMServoDriver pca = Adafruit_PWMServoDriver();
WebServer server(80);

// ======================================================
// WIFI
// ======================================================
const char* ssid = "YOUR_WIFI_NAME";
const char* password = "YOUR_WIFI_PASSWORD";

// ======================================================
// PCA9685
// ======================================================
#define SERVOMIN 150
#define SERVOMAX 450

#define SERVO1_CHANNEL 0
#define SERVO2_CHANNEL 1
#define SERVO3_CHANNEL 2

// ======================================================
// L298N
// ======================================================
#define ENA 5
#define IN1 6
#define IN2 7

#define ENB 10
#define IN3 11
#define IN4 12

// ======================================================
// MOTOR
// ======================================================
bool motorsEnabled = false;
int motorPWM = 150;
const int MAX_RPM = 25000;

// Flywheel constants
const float FLYWHEEL_RADIUS = 0.0165;
const float EFFICIENCY      = 0.85;
const float LOAD_FACTOR     = 0.90;

// ======================================================
// SERVO STATE
// ======================================================
int servo1Angle = 90;
int servo2Angle = 90;
int servo2RelativeAngle = 0;
int servo2BaseAngle = 90;   // NEW: calibrated zero reference for tilt

int servo3Angle = 0;
int servo3Direction = 1;
const int servo3Step = 1;

int servo1LastAngle = -1;
int servo2LastAngle = -1;
int servo3LastAngle = -1;

// Servo 3 modes
bool servo3Auto    = false;
bool servo3Launch  = false;
bool launchForward = true;

// ======================================================
// LAUNCH HEIGHT
// ======================================================
float launchHeightM = 0.0;  // meters above ground, set from UI

// ======================================================
// TIMING
// ======================================================
unsigned long previousMillis = 0;
const int interval = 20;

// ======================================================
// UTILS
// ======================================================
int angleToPulse(int angle) {
  return map(angle, 0, 180, SERVOMIN, SERVOMAX);
}

int estimateRPM() {
  return (motorPWM * MAX_RPM) / 255;
}

float estimateLaunchSpeed() {
  float rpm     = estimateRPM() * LOAD_FACTOR;
  float omega   = rpm * 2.0 * PI / 60.0;
  float vTheory = omega * FLYWHEEL_RADIUS;
  return vTheory * EFFICIENCY;
}

// Real launch angle in degrees relative to calibrated base
int getLaunchAngleDeg() {
  return servo2Angle - servo2BaseAngle;
}

// ======================================================
// SERVO UPDATE
// ======================================================
void updateServo1() {
  if (servo1Angle == servo1LastAngle) return;
  servo1LastAngle = servo1Angle;
  pca.setPWM(SERVO1_CHANNEL, 0, angleToPulse(180 - servo1Angle));
}

void updateServo2() {
  if (servo2Angle == servo2LastAngle) return;
  servo2LastAngle = servo2Angle;
  servo2RelativeAngle = servo2Angle - servo2BaseAngle;
  pca.setPWM(SERVO2_CHANNEL, 0, angleToPulse(servo2Angle));
}

void updateServo3() {
  if (servo3Angle == servo3LastAngle) return;
  servo3LastAngle = servo3Angle;
  pca.setPWM(SERVO3_CHANNEL, 0, angleToPulse(servo3Angle));
}

// ======================================================
// MOTORS
// ======================================================
void updateMotors() {
  if (motorsEnabled) {
    digitalWrite(IN1, LOW);
    digitalWrite(IN2, HIGH);
    digitalWrite(IN3, HIGH);
    digitalWrite(IN4, LOW);
    analogWrite(ENA, motorPWM);
    analogWrite(ENB, motorPWM);
  } else {
    analogWrite(ENA, 0);
    analogWrite(ENB, 0);
  }
}

// ======================================================
// BALLISTICS
// Returns CSV: speed_ms, speed_fps, range_m, range_ft,
//              maxH_m, maxH_ft, tof_s, launchAngleDeg
// Uses launch height (h0) for full projectile motion
// ======================================================
void handleBallistics() {
  float v0      = estimateLaunchSpeed();
  float deg     = (float)getLaunchAngleDeg();
  float rad     = deg * PI / 180.0;
  float g       = 9.81;
  float h0      = launchHeightM;

  float vx = v0 * cos(rad);
  float vy = v0 * sin(rad);

  // Solve y(t) = h0 + vy*t - 0.5*g*t^2 = 0
  // 0.5*g*t^2 - vy*t - h0 = 0
  float a   = 0.5 * g;
  float b   = -vy;
  float c   = -h0;
  float disc = b * b - 4.0 * a * c;

  float tof = 0;
  if (disc >= 0) {
    float t1 = (-b + sqrt(disc)) / (2.0 * a);
    float t2 = (-b - sqrt(disc)) / (2.0 * a);
    tof = max(t1, t2);
    if (tof < 0) tof = 0;
  }

  float range = vx * tof;
  if (range < 0) range = 0;

  float maxH = h0 + (vy > 0 ? (vy * vy) / (2.0 * g) : 0);

  String payload =
    String(v0, 2)              + "," +
    String(v0 * 3.28084, 2)   + "," +
    String(range, 2)           + "," +
    String(range * 3.28084, 2) + "," +
    String(maxH, 2)            + "," +
    String(maxH * 3.28084, 2)  + "," +
    String(tof, 2)             + "," +
    String(deg, 1);

  server.send(200, "text/plain", payload);
}

// ======================================================
// WEBPAGE
// ======================================================
String webpage() {
return R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
<title>ESP32 Turret</title>
<style>
* {
  box-sizing: border-box;
  user-select: none;
  -webkit-user-select: none;
  -webkit-tap-highlight-color: transparent;
  touch-action: manipulation;
}
body {
  margin: 0;
  padding: 12px;
  background: #111;
  color: white;
  font-family: Arial;
  text-align: center;
}
.section {
  background: #1f1f1f;
  border-radius: 16px;
  padding: 16px;
  margin-bottom: 16px;
}
button {
  width: 140px;
  height: 70px;
  font-size: 20px;
  border: none;
  border-radius: 12px;
  margin: 6px;
  background: #333;
  color: white;
}
button:active { background: #666; }
.smallButton {
  width: 120px;
  height: 60px;
  font-size: 18px;
}
.wideButton {
  width: 200px;
  height: 50px;
  font-size: 16px;
}
.info {
  font-size: 20px;
  margin-top: 10px;
}
.switch {
  transform: scale(1.8);
  margin: 10px;
}
.angleRow {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10px;
  margin: 10px 0;
}
.angleRow label {
  font-size: 18px;
  width: 80px;
  text-align: right;
}
.angleRow input {
  width: 80px;
  height: 44px;
  font-size: 20px;
  text-align: center;
  border-radius: 10px;
  border: none;
  background: #333;
  color: white;
}
.angleRow button {
  width: 100px;
  height: 44px;
  font-size: 16px;
  margin: 0;
}
.calBox {
  background: #252525;
  border-radius: 12px;
  padding: 12px;
  margin-top: 14px;
  border: 1px solid #3a3a3a;
}
.calBox p {
  margin: 0 0 10px 0;
  font-size: 14px;
  color: #aaa;
}
.statGrid {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 10px;
  margin-top: 12px;
}
.statBox {
  background: #2a2a2a;
  border-radius: 12px;
  padding: 10px 6px;
}
.statLabel {
  font-size: 13px;
  color: #aaa;
  margin-bottom: 4px;
}
.statVal {
  font-size: 22px;
  font-weight: bold;
  color: #4cf;
}
.statUnit {
  font-size: 13px;
  color: #888;
}
canvas {
  margin-top: 14px;
  border-radius: 10px;
  background: #222;
  width: 100%;
  max-width: 500px;
}
.eqBox {
  background: #2a2a2a;
  border-radius: 10px;
  padding: 12px;
  margin-top: 12px;
  font-size: 13px;
  color: #aaa;
  text-align: left;
  line-height: 2.2;
}
.eqBox .eqTitle {
  color: white;
  font-size: 15px;
  font-weight: bold;
  display: block;
  margin-bottom: 4px;
}
.eqBox .eq {
  display: block;
  color: #4cf;
  font-family: Arial;
  padding-left: 8px;
}
.eqBox .eqDesc {
  color: #888;
  font-size: 12px;
  padding-left: 8px;
  display: block;
  margin-bottom: 4px;
}
.heightRow {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10px;
  margin: 12px 0 4px 0;
}
.heightRow label {
  font-size: 16px;
  color: #aaa;
  text-align: right;
  width: 160px;
}
.heightRow input {
  width: 90px;
  height: 44px;
  font-size: 20px;
  text-align: center;
  border-radius: 10px;
  border: none;
  background: #333;
  color: white;
}
.heightRow button {
  width: 80px;
  height: 44px;
  font-size: 15px;
  margin: 0;
}
</style>
</head>
<body>
<h1>ESP32 Turret Control</h1>

<!-- ================= SERVO CONTROL ================= -->
<div class="section">
<h2>Servo Control</h2>

<button ontouchstart="start('/up')" ontouchend="stop()"
        onmousedown="start('/up')" onmouseup="stop()">UP</button>
<br>
<button ontouchstart="start('/left')" ontouchend="stop()"
        onmousedown="start('/left')" onmouseup="stop()">LEFT</button>
<button ontouchstart="start('/right')" ontouchend="stop()"
        onmousedown="start('/right')" onmouseup="stop()">RIGHT</button>
<br>
<button ontouchstart="start('/down')" ontouchend="stop()"
        onmousedown="start('/down')" onmouseup="stop()">DOWN</button>

<div class="info">
  Tilt Angle: <span id="angle">0</span> degrees
</div>

<br>

<div class="angleRow">
  <label>Pan:</label>
  <input type="number" id="servo1Input" min="0" max="180" placeholder="0-180"
    style="-webkit-user-select:text; user-select:text;">
  <button onclick="setServo1()">SET</button>
</div>

<div class="angleRow">
  <label>Tilt:</label>
  <input type="number" id="servo2Input" min="0" max="180" placeholder="0-180"
    style="-webkit-user-select:text; user-select:text;">
  <button onclick="setServo2()">SET</button>
</div>

<!-- Tilt calibration -->
<div class="calBox">
  <p>
    Set the current tilt position as the new horizontal zero reference.
    Point the turret perfectly flat, then press the button below.
  </p>
  <button class="wideButton" onclick="calibrateTilt()">
    SET AS ZERO TILT
  </button>
  <div class="info" style="font-size:15px; margin-top:8px;">
    Current zero reference: <span id="baseAngle">90</span> degrees (servo)
  </div>
</div>

</div>

<!-- ================= MOTORS ================= -->
<div class="section">
<h2>Motors</h2>
<input type="checkbox" class="switch" onclick="fetch('/motorToggle')">
<br>
<button class="smallButton" onclick="fetch('/speedDown')">-10</button>
<button class="smallButton" onclick="fetch('/speedUp')">+10</button>
<div class="info" id="motor">PWM | RPM</div>
</div>

<!-- ================= LAUNCHER ================= -->
<div class="section">
<h2>Launcher</h2>
<label>Auto Sweep</label>
<br>
<input type="checkbox" class="switch" onclick="fetch('/servo3toggle')">
<br><br>
<button class="smallButton" onclick="fetch('/singleLaunch')">SINGLE</button>
</div>

<!-- ================= BALLISTICS ================= -->
<div class="section">
<h2>Ballistics</h2>

<!-- Launch height input -->
<div class="heightRow">
  <label>Launch height (meters):</label>
  <input type="number" id="heightInput" min="0" step="0.01" placeholder="e.g. 0.25"
    style="-webkit-user-select:text; user-select:text;">
  <button onclick="setHeight()">SET</button>
</div>
<div style="font-size:13px; color:#888; margin-bottom:8px;">
  Height from ground to where projectile exits the turret
</div>

<div class="statGrid">
  <div class="statBox">
    <div class="statLabel">Launch Speed</div>
    <div class="statVal"><span id="bSpeedMs">--</span></div>
    <div class="statUnit">meters per second</div>
  </div>
  <div class="statBox">
    <div class="statLabel">Launch Speed</div>
    <div class="statVal"><span id="bSpeedFps">--</span></div>
    <div class="statUnit">feet per second</div>
  </div>
  <div class="statBox">
    <div class="statLabel">Range</div>
    <div class="statVal"><span id="bRangeM">--</span></div>
    <div class="statUnit">meters</div>
  </div>
  <div class="statBox">
    <div class="statLabel">Range</div>
    <div class="statVal"><span id="bRangeFt">--</span></div>
    <div class="statUnit">feet</div>
  </div>
  <div class="statBox">
    <div class="statLabel">Max Height</div>
    <div class="statVal"><span id="bMaxHm">--</span></div>
    <div class="statUnit">meters</div>
  </div>
  <div class="statBox">
    <div class="statLabel">Max Height</div>
    <div class="statVal"><span id="bMaxHft">--</span></div>
    <div class="statUnit">feet</div>
  </div>
  <div class="statBox">
    <div class="statLabel">Time of Flight</div>
    <div class="statVal"><span id="bTof">--</span></div>
    <div class="statUnit">seconds</div>
  </div>
  <div class="statBox">
    <div class="statLabel">Launch Angle</div>
    <div class="statVal"><span id="bAngle">--</span></div>
    <div class="statUnit">degrees</div>
  </div>
</div>

<!-- Trajectory canvas -->
<canvas id="traj" height="180"></canvas>

<!-- Equations — plain text labels -->
<div class="eqBox">
  <span class="eqTitle">Equations Used</span>

  <span class="eq">
    Initial Speed = (RPM x LoadFactor x 2 x pi x FlywheelRadius) / 60 x Efficiency
  </span>
  <span class="eqDesc">
    LoadFactor = 0.90, FlywheelRadius = 0.0165 m, Efficiency = 0.85
  </span>

  <span class="eq">
    Horizontal position at time t = InitialSpeed x cos(LaunchAngle) x t
  </span>
  <span class="eqDesc">
    Horizontal velocity is constant (no air resistance assumed)
  </span>

  <span class="eq">
    Vertical position at time t = LaunchHeight + InitialSpeed x sin(LaunchAngle) x t - 0.5 x 9.81 x t squared
  </span>
  <span class="eqDesc">
    Starts from launch height above ground, gravity pulls down at 9.81 m/s squared
  </span>

  <span class="eq">
    Range = HorizontalSpeed x TimeOfFlight
  </span>
  <span class="eqDesc">
    Time of flight solved by setting vertical position equal to zero
  </span>

  <span class="eq">
    Max Height = LaunchHeight + (VerticalSpeed squared) / (2 x 9.81)
  </span>
  <span class="eqDesc">
    Peak of arc where vertical velocity equals zero
  </span>

  <span class="eq">
    Time of Flight = solved from: 0.5 x 9.81 x t squared - VerticalSpeed x t - LaunchHeight = 0
  </span>
  <span class="eqDesc">
    Quadratic formula used, positive root taken
  </span>
</div>

</div><!-- end ballistics -->

<script>
let hold = null;

function start(url) {
  fetch(url);
  hold = setInterval(() => fetch(url), 60);
}
function stop() {
  clearInterval(hold);
  hold = null;
}

function setServo1() {
  const val = parseInt(document.getElementById('servo1Input').value);
  if (isNaN(val) || val < 0 || val > 180) { alert('Enter 0 to 180'); return; }
  fetch('/setServo1?angle=' + val);
}

function setServo2() {
  const val = parseInt(document.getElementById('servo2Input').value);
  if (isNaN(val) || val < 0 || val > 180) { alert('Enter 0 to 180'); return; }
  fetch('/setServo2?angle=' + val);
}

function calibrateTilt() {
  fetch('/calibrateTilt')
    .then(r => r.text())
    .then(v => {
      document.getElementById('baseAngle').innerText = v;
    });
}

function setHeight() {
  const val = parseFloat(document.getElementById('heightInput').value);
  if (isNaN(val) || val < 0) { alert('Enter a positive height in meters'); return; }
  fetch('/setHeight?h=' + val.toFixed(3));
}

// ---- Trajectory canvas ----
function drawTrajectory(v0, angleDeg, h0) {
  const canvas = document.getElementById('traj');
  const ctx    = canvas.getContext('2d');
  const W      = canvas.width  = canvas.offsetWidth;
  const H      = canvas.height = 200;
  ctx.clearRect(0, 0, W, H);

  const g   = 9.81;
  const rad = angleDeg * Math.PI / 180;
  const vx  = v0 * Math.cos(rad);
  const vy  = v0 * Math.sin(rad);

  // Time of flight via quadratic
  const qa   = 0.5 * g;
  const qb   = -vy;
  const qc   = -h0;
  const disc = qb * qb - 4 * qa * qc;
  let tof    = 0;
  if (disc >= 0) {
    const t1 = (-qb + Math.sqrt(disc)) / (2 * qa);
    const t2 = (-qb - Math.sqrt(disc)) / (2 * qa);
    tof = Math.max(t1, t2);
    if (tof < 0) tof = 0.01;
  } else {
    tof = 0.01;
  }

  const range  = Math.max(vx * tof, 0.01);
  const peakExtra = vy > 0 ? (vy * vy) / (2 * g) : 0;
  const maxH   = Math.max(h0 + peakExtra, h0 + 0.01);

  const padL = 42, padR = 12, padT = 20, padB = 32;
  const plotW = W - padL - padR;
  const plotH = H - padT - padB;
  const yScale = maxH * 1.2;

  function toCanvas(x, y) {
    return {
      cx: padL + (x / range) * plotW,
      cy: padT + plotH - (y / yScale) * plotH
    };
  }

  // Grid lines
  ctx.strokeStyle = '#2e2e2e';
  ctx.lineWidth = 1;
  for (let i = 0; i <= 4; i++) {
    const y = padT + (plotH / 4) * i;
    ctx.beginPath(); ctx.moveTo(padL, y); ctx.lineTo(padL + plotW, y); ctx.stroke();
    const x = padL + (plotW / 4) * i;
    ctx.beginPath(); ctx.moveTo(x, padT); ctx.lineTo(x, padT + plotH); ctx.stroke();
  }

  // Axis labels
  ctx.fillStyle = '#777';
  ctx.font = '11px Arial';
  ctx.textAlign = 'right';
  ctx.fillText(yScale.toFixed(1) + 'm', padL - 3, padT + 8);
  ctx.fillText(h0.toFixed(2) + 'm', padL - 3, padT + plotH + 4);
  ctx.textAlign = 'center';
  ctx.fillText('0m', padL, padT + plotH + 18);
  ctx.fillText(range.toFixed(1) + 'm', padL + plotW, padT + plotH + 18);
  ctx.fillText((range / 2).toFixed(1) + 'm', padL + plotW / 2, padT + plotH + 18);

  // Ground line
  const groundY = padT + plotH - (h0 / yScale) * plotH;
  // only draw if h0 > 0
  if (h0 > 0) {
    ctx.strokeStyle = '#555';
    ctx.setLineDash([4, 4]);
    ctx.beginPath();
    ctx.moveTo(padL, padT + plotH);
    ctx.lineTo(padL + plotW, padT + plotH);
    ctx.stroke();
    ctx.setLineDash([]);
  }

  // Trajectory curve
  ctx.beginPath();
  ctx.strokeStyle = '#4cf';
  ctx.lineWidth = 2.5;
  const steps = 150;
  for (let i = 0; i <= steps; i++) {
    const t = (i / steps) * tof;
    const x = vx * t;
    const y = h0 + vy * t - 0.5 * g * t * t;
    const p = toCanvas(x, Math.max(0, y));
    if (i === 0) ctx.moveTo(p.cx, p.cy);
    else         ctx.lineTo(p.cx, p.cy);
  }
  ctx.stroke();

  // Launch dot
  const p0 = toCanvas(0, h0);
  ctx.beginPath();
  ctx.arc(p0.cx, p0.cy, 5, 0, 2 * Math.PI);
  ctx.fillStyle = '#4cf'; ctx.fill();

  // Peak dot
  if (vy > 0) {
    const tPeak = vy / g;
    const xPeak = vx * tPeak;
    const yPeak = h0 + vy * tPeak - 0.5 * g * tPeak * tPeak;
    const pPeak = toCanvas(xPeak, yPeak);
    ctx.beginPath();
    ctx.arc(pPeak.cx, pPeak.cy, 4, 0, 2 * Math.PI);
    ctx.fillStyle = '#fa0'; ctx.fill();
  }

  // Landing dot
  const pLand = toCanvas(range, 0);
  ctx.beginPath();
  ctx.arc(pLand.cx, pLand.cy, 5, 0, 2 * Math.PI);
  ctx.fillStyle = '#f44'; ctx.fill();

  // Legend
  ctx.font = '11px Arial';
  ctx.textAlign = 'left';
  ctx.fillStyle = '#4cf'; ctx.fillText('Launch', padL + 10, padT + 14);
  ctx.fillStyle = '#fa0'; ctx.fillText('Peak',   padL + 75,  padT + 14);
  ctx.fillStyle = '#f44'; ctx.fillText('Landing',padL + 130, padT + 14);
}

// ---- Polling ----
setInterval(() => {
  fetch('/angle')
    .then(r => r.text())
    .then(v => document.getElementById('angle').innerText = v);
}, 500);

setInterval(() => {
  fetch('/motorstats')
    .then(r => r.text())
    .then(v => document.getElementById('motor').innerText = v);
}, 500);

let lastH0 = 0;

setInterval(() => {
  fetch('/ballistics')
    .then(r => r.text())
    .then(data => {
      const p = data.split(',');
      if (p.length < 8) return;
      const v0ms   = parseFloat(p[0]);
      const v0fps  = parseFloat(p[1]);
      const rngM   = parseFloat(p[2]);
      const rngFt  = parseFloat(p[3]);
      const maxHm  = parseFloat(p[4]);
      const maxHft = parseFloat(p[5]);
      const tof    = parseFloat(p[6]);
      const deg    = parseFloat(p[7]);

      document.getElementById('bSpeedMs').innerText  = v0ms.toFixed(2);
      document.getElementById('bSpeedFps').innerText = v0fps.toFixed(1);
      document.getElementById('bRangeM').innerText   = rngM.toFixed(2);
      document.getElementById('bRangeFt').innerText  = rngFt.toFixed(1);
      document.getElementById('bMaxHm').innerText    = maxHm.toFixed(2);
      document.getElementById('bMaxHft').innerText   = maxHft.toFixed(1);
      document.getElementById('bTof').innerText      = tof.toFixed(2);
      document.getElementById('bAngle').innerText    = deg.toFixed(1);

      drawTrajectory(v0ms, deg, lastH0);
    });
}, 600);
</script>
</body>
</html>
)rawliteral";
}

// ======================================================
// HANDLERS
// ======================================================
void handleUp() {
  servo2Angle += 1;
  servo2Angle = constrain(servo2Angle, 0, 180);
  servo2RelativeAngle = servo2Angle - servo2BaseAngle;
  updateServo2();
  server.send(200);
}

void handleDown() {
  servo2Angle -= 1;
  servo2Angle = constrain(servo2Angle, 0, 180);
  servo2RelativeAngle = servo2Angle - servo2BaseAngle;
  updateServo2();
  server.send(200);
}

void handleLeft() {
  servo1Angle -= 1;
  servo1Angle = constrain(servo1Angle, 0, 180);
  updateServo1();
  server.send(200);
}

void handleRight() {
  servo1Angle += 1;
  servo1Angle = constrain(servo1Angle, 0, 180);
  updateServo1();
  server.send(200);
}

void handleSetServo1() {
  if (server.hasArg("angle")) {
    servo1Angle = constrain(server.arg("angle").toInt(), 0, 180);
    updateServo1();
  }
  server.send(200);
}

void handleSetServo2() {
  if (server.hasArg("angle")) {
    servo2Angle = constrain(server.arg("angle").toInt(), 0, 180);
    servo2RelativeAngle = servo2Angle - servo2BaseAngle;
    updateServo2();
  }
  server.send(200);
}

// NEW: set current tilt position as the horizontal zero reference
void handleCalibrateTilt() {
  servo2BaseAngle     = servo2Angle;
  servo2RelativeAngle = 0;
  server.send(200, "text/plain", String(servo2BaseAngle));
}

// NEW: set launch height from UI
void handleSetHeight() {
  if (server.hasArg("h")) {
    launchHeightM = server.arg("h").toFloat();
    launchHeightM = max(0.0f, launchHeightM);
  }
  server.send(200);
}

// ======================================================
// DISPLAY
// ======================================================
void handleAngle() {
  server.send(200, "text/plain", String(servo2RelativeAngle));
}

void handleMotorStats() {
  server.send(200, "text/plain",
    "PWM: " + String(motorPWM) + " | RPM: " + String(estimateRPM()));
}

// ======================================================
// MOTOR CONTROL
// ======================================================
void handleMotorToggle() {
  motorsEnabled = !motorsEnabled;
  updateMotors();
  server.send(200);
}

void handleSpeedUp() {
  motorPWM = min(255, motorPWM + 10);
  updateMotors();
  server.send(200);
}

void handleSpeedDown() {
  motorPWM = max(0, motorPWM - 10);
  updateMotors();
  server.send(200);
}

// ======================================================
// SERVO 3 MODES
// ======================================================
void handleServo3Toggle() {
  servo3Auto = !servo3Auto;
  if (servo3Auto) {
    servo3Angle     = 0;
    servo3Direction = 1;
    servo3Launch    = false;
  } else {
    servo3Launch    = false;
    servo3Angle     = 0;
    servo3LastAngle = -1;
    updateServo3();
  }
  server.send(200);
}

void handleSingleLaunch() {
  servo3Auto      = false;
  servo3Launch    = true;
  launchForward   = true;
  servo3Angle     = 0;
  servo3Direction = 1;
  servo3LastAngle = -1;
  updateServo3();
  server.send(200);
}

// ======================================================
// SETUP
// ======================================================
void setup() {
  Serial.begin(115200);

  esp_task_wdt_config_t wdt_config = {
    .timeout_ms     = 10000,
    .idle_core_mask = 0,
    .trigger_panic  = false
  };
  esp_task_wdt_init(&wdt_config);
  esp_task_wdt_add(NULL);

  Wire.begin(8, 9);
  pca.begin();
  pca.setPWMFreq(50);

  pinMode(ENA, OUTPUT);
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(ENB, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);

  WiFi.softAP(ssid, password);
  Serial.println(WiFi.softAPIP());

  server.on("/", [](){server.send(200, "text/html", webpage());});
  server.on("/up",            handleUp);
  server.on("/down",          handleDown);
  server.on("/left",          handleLeft);
  server.on("/right",         handleRight);
  server.on("/angle",         handleAngle);
  server.on("/motorstats",    handleMotorStats);
  server.on("/motorToggle",   handleMotorToggle);
  server.on("/speedUp",       handleSpeedUp);
  server.on("/speedDown",     handleSpeedDown);
  server.on("/servo3toggle",  handleServo3Toggle);
  server.on("/singleLaunch",  handleSingleLaunch);
  server.on("/setServo1",     handleSetServo1);
  server.on("/setServo2",     handleSetServo2);
  server.on("/ballistics",    handleBallistics);
  server.on("/calibrateTilt", handleCalibrateTilt);  // NEW
  server.on("/setHeight",     handleSetHeight);       // NEW

  server.begin();

  servo3LastAngle = -1;
  updateServo3();
}

// ======================================================
// LOOP
// ======================================================
void loop() {
  esp_task_wdt_reset();
  server.handleClient();

  unsigned long currentMillis = millis();
  if (currentMillis - previousMillis < interval) return;
  previousMillis = currentMillis;

  // ---------- AUTO SWEEP ----------
  if (servo3Auto) {
    servo3Angle += servo3Direction * servo3Step;
    if (servo3Angle >= 180) {
      servo3Angle     = 180;
      servo3Direction = -1;
    } else if (servo3Angle <= 0) {
      servo3Angle     = 0;
      servo3Direction = 1;
    }
    updateServo3();
    return;
  }

  // ---------- SINGLE LAUNCH ----------
  if (servo3Launch) {
    servo3Angle += servo3Direction * servo3Step;
    if (launchForward) {
      if (servo3Angle >= 180) {
        servo3Angle     = 180;
        launchForward   = false;
        servo3Direction = -1;
      }
    } else {
      if (servo3Angle <= 0) {
        servo3Angle     = 0;
        servo3Launch    = false;
        servo3Direction = 1;
      }
    }
    updateServo3();
  }
}