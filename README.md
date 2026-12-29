# WiFi-Controlled Flywheel Turret

A turret with servo aiming and a flywheel launcher, controlled from a web page hosted on an ESP32-S3. The page estimates the trajectory from flywheel speed, launch angle and launch height, and draws it live.

![Turret](images/turret1.jpg)

![Turret, second view](images/turret2.jpg)

![Turret, third view](images/turret3.jpg)

## Code
- `kjturret1/`: main firmware with the web interface, ballistics estimate and trajectory view
- `earlier-version/pcaservo/`: earlier version with basic servo and motor controls

## Hardware
ESP32-S3, PCA9685 servo driver, L298N motor driver, 3 servos, 2 flywheel motors, 3S LiPo

| Signal | GPIO |
|---|---|
| Motor A: ENA, IN1, IN2 | 5, 6, 7 |
| Motor B: ENB, IN3, IN4 | 10, 11, 12 |
| PCA9685 channels 0, 1, 2 | Pan, tilt, launcher |

## Setup
1. Install the ESP32 board package and the Adafruit PWM Servo Driver library.
2. Set `ssid` and `password` in the sketch. The password needs at least 8 characters.
3. Upload, join that WiFi network, and open the IP address shown in the Serial Monitor.

Part of [my portfolio](https://marshyb01.github.io/).
