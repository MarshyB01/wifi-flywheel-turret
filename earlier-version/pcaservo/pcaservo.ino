#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

Adafruit_PWMServoDriver pca = Adafruit_PWMServoDriver();
WebServer server(80);

// ========================================
// WIFI ACCESS POINT
// ========================================
const char* ssid = "YOUR_WIFI_NAME";
const char* password = "YOUR_WIFI_PASSWORD";

// ========================================
// PCA9685 SERVO SETTINGS
// ========================================
#define SERVOMIN 100
#define SERVOMAX 500

#define SERVO1_CHANNEL 0
#define SERVO2_CHANNEL 1
#define SERVO3_CHANNEL 2

// ========================================
// L298N MOTOR DRIVER PINS
// ========================================
#define ENA 5
#define IN1 6
#define IN2 7

#define ENB 10
#define IN3 11
#define IN4 12

// ========================================
// SERVO STARTING POSITIONS
// ========================================
int servo1Angle = 90;
int servo2Angle = 90;

int servo3Angle = 0;
int servo3Direction = 1;

// ========================================
// SERVO 3 STATES
// ========================================
bool servo3Auto = false;
bool servo3Launch = false;
bool launchForward = true;

// ========================================
// MOTOR SETTINGS
// ========================================
bool motorsEnabled = false;
int motorSpeed = 40;

// ========================================
// SERVO HOLD CONTROL
// ========================================
int servo1Dir = 0;
int servo2Dir = 0;

// ========================================
// TIMING
// ========================================
unsigned long previousMillis = 0;
const int interval = 20;

// ========================================
// ANGLE TO PWM
// ========================================
int angleToPulse(int angle) {
  return map(angle, 0, 180, SERVOMIN, SERVOMAX);
}

// ========================================
// UPDATE SERVOS
// ========================================
void updateServo1() {
  pca.setPWM(
    SERVO1_CHANNEL,
    0,
    angleToPulse(servo1Angle)
  );
}

void updateServo2() {
  pca.setPWM(
    SERVO2_CHANNEL,
    0,
    angleToPulse(servo2Angle)
  );
}

void updateServo3() {
  pca.setPWM(
    SERVO3_CHANNEL,
    0,
    angleToPulse(servo3Angle)
  );
}

// ========================================
// UPDATE MOTORS
// ========================================
void updateMotors() {

  if (motorsEnabled) {

    // Forward direction
    digitalWrite(IN1, LOW);
    digitalWrite(IN2, HIGH);

    digitalWrite(IN3, HIGH);
    digitalWrite(IN4, LOW);

    analogWrite(ENA, motorSpeed);
    analogWrite(ENB, motorSpeed);
  }

  else {

    analogWrite(ENA, 0);
    analogWrite(ENB, 0);
  }
}

// ========================================
// WEBPAGE
// ========================================
String webpage() {

  return R"rawliteral(
<!DOCTYPE html>
<html>

<head>

<title>ESP32 Turret</title>

<style>

body {
  font-family: Arial;
  text-align: center;
  margin-top: 30px;
}

button {
  width: 160px;
  height: 70px;
  font-size: 18px;
  margin: 10px;
}

.switch {
  transform: scale(1.6);
  margin: 20px;
}

</style>

</head>

<body>

<h1>ESP32 Turret Control</h1>

<!-- ===================== -->
<!-- SERVO 1 -->
<!-- ===================== -->

<h2>Servo 1</h2>

<button
onmousedown="fetch('/s1left')"
onmouseup="fetch('/s1stop')"
ontouchstart="fetch('/s1left')"
ontouchend="fetch('/s1stop')">
LEFT
</button>

<button
onmousedown="fetch('/s1right')"
onmouseup="fetch('/s1stop')"
ontouchstart="fetch('/s1right')"
ontouchend="fetch('/s1stop')">
RIGHT
</button>

<!-- ===================== -->
<!-- SERVO 2 -->
<!-- ===================== -->

<h2>Servo 2</h2>

<button
onmousedown="fetch('/s2left')"
onmouseup="fetch('/s2stop')"
ontouchstart="fetch('/s2left')"
ontouchend="fetch('/s2stop')">
LEFT
</button>

<button
onmousedown="fetch('/s2right')"
onmouseup="fetch('/s2stop')"
ontouchstart="fetch('/s2right')"
ontouchend="fetch('/s2stop')">
RIGHT
</button>

<hr>

<!-- ===================== -->
<!-- MOTOR CONTROLS -->
<!-- ===================== -->

<h2>Flywheel Motors</h2>

<label>Motors ON/OFF</label>
<br><br>

<input
type="checkbox"
class="switch"
onclick="fetch('/motorToggle')">

<br><br>

<button onclick="fetch('/speedDown')">
Speed -10
</button>

<button onclick="fetch('/speedUp')">
Speed +10
</button>

<hr>

<!-- ===================== -->
<!-- SERVO 3 -->
<!-- ===================== -->

<h2>Servo 3 Launcher</h2>

<label>Auto Sweep ON/OFF</label>
<br><br>

<input
type="checkbox"
class="switch"
onclick="fetch('/servo3toggle')">

<br><br>

<button onclick="fetch('/singleLaunch')">
Single Launch
</button>

</body>
</html>
)rawliteral";
}

// ========================================
// ROOT PAGE
// ========================================
void handleRoot() {
  server.send(200, "text/html", webpage());
}

// ========================================
// SERVO 1 CONTROLS
// ========================================
void handleS1Left() {
  servo1Dir = -1;
  server.send(200);
}

void handleS1Right() {
  servo1Dir = 1;
  server.send(200);
}

void handleS1Stop() {
  servo1Dir = 0;
  server.send(200);
}

// ========================================
// SERVO 2 CONTROLS
// ========================================
void handleS2Left() {
  servo2Dir = -1;
  server.send(200);
}

void handleS2Right() {
  servo2Dir = 1;
  server.send(200);
}

void handleS2Stop() {
  servo2Dir = 0;
  server.send(200);
}

// ========================================
// MOTOR CONTROLS
// ========================================
void handleMotorToggle() {

  motorsEnabled = !motorsEnabled;

  updateMotors();

  server.send(200);
}

void handleSpeedUp() {

  motorSpeed += 10;

  if (motorSpeed > 255)
    motorSpeed = 255;

  updateMotors();

  server.send(200);
}

void handleSpeedDown() {

  motorSpeed -= 10;

  if (motorSpeed < 0)
    motorSpeed = 0;

  updateMotors();

  server.send(200);
}

// ========================================
// SERVO 3 CONTROLS
// ========================================
void handleServo3Toggle() {

  servo3Auto = !servo3Auto;

  if (!servo3Auto) {

    servo3Launch = false;

    servo3Angle = 0;

    updateServo3();
  }

  server.send(200);
}

void handleSingleLaunch() {

  servo3Auto = false;

  servo3Launch = true;

  launchForward = true;

  servo3Angle = 0;

  server.send(200);
}

// ========================================
// SETUP
// ========================================
void setup() {

  Serial.begin(115200);

  // I2C
  Wire.begin(8, 9);

  // PCA9685
  pca.begin();
  pca.setPWMFreq(50);

  // L298N Pins
  pinMode(ENA, OUTPUT);
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);

  pinMode(ENB, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);

  // Initial servo positions
  updateServo1();
  updateServo2();
  updateServo3();

  // Motors OFF initially
  updateMotors();

  // Start WiFi AP
  WiFi.softAP(ssid, password);

  Serial.println();
  Serial.println("WiFi Started");

  Serial.print("IP Address: ");
  Serial.println(WiFi.softAPIP());

  // Web routes
  server.on("/", handleRoot);

  // Servo 1
  server.on("/s1left", handleS1Left);
  server.on("/s1right", handleS1Right);
  server.on("/s1stop", handleS1Stop);

  // Servo 2
  server.on("/s2left", handleS2Left);
  server.on("/s2right", handleS2Right);
  server.on("/s2stop", handleS2Stop);

  // Motors
  server.on("/motorToggle", handleMotorToggle);
  server.on("/speedUp", handleSpeedUp);
  server.on("/speedDown", handleSpeedDown);

  // Servo 3
  server.on("/servo3toggle", handleServo3Toggle);
  server.on("/singleLaunch", handleSingleLaunch);

  // Start server
  server.begin();

  Serial.println("Web Server Started");
}

// ========================================
// MAIN LOOP
// ========================================
void loop() {

  server.handleClient();

  unsigned long currentMillis = millis();

  if (currentMillis - previousMillis >= interval) {

    previousMillis = currentMillis;

    // ====================================
    // SERVO 1 HOLD MOVEMENT
    // ====================================
    if (servo1Dir != 0) {

      servo1Angle += servo1Dir;

      servo1Angle = constrain(
        servo1Angle,
        0,
        180
      );

      updateServo1();
    }

    // ====================================
    // SERVO 2 HOLD MOVEMENT
    // ====================================
    if (servo2Dir != 0) {

      servo2Angle += servo2Dir;

      servo2Angle = constrain(
        servo2Angle,
        0,
        180
      );

      updateServo2();
    }

    // ====================================
    // SERVO 3 AUTO SWEEP
    // ====================================
    if (servo3Auto) {

      servo3Angle += servo3Direction;

      if (servo3Angle >= 180) {

        servo3Angle = 180;

        servo3Direction = -1;
      }

      if (servo3Angle <= 0) {

        servo3Angle = 0;

        servo3Direction = 1;
      }

      updateServo3();
    }

    // ====================================
    // SERVO 3 SINGLE LAUNCH
    // ====================================
    if (servo3Launch) {

      if (launchForward) {

        servo3Angle += 3;

        if (servo3Angle >= 180) {

          servo3Angle = 180;

          launchForward = false;
        }
      }

      else {

        servo3Angle -= 3;

        if (servo3Angle <= 0) {

          servo3Angle = 0;

          servo3Launch = false;
        }
      }

      updateServo3();
    }
  }
}