// ---------- BLYNK CONFIG ----------
#define BLYNK_TEMPLATE_ID "TMPL6USGtejcg"
#define BLYNK_TEMPLATE_NAME "Hopper Weight"
#define BLYNK_AUTH_TOKEN "aznrArCKpe5EhjazCmgsJ_oc4knctES7"
#define BLYNK_PRINT Serial

// ---------- LIBRARIES ----------
#include <ESP32Servo.h>
#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include "HX711.h"
#include <TimeLib.h>
#include <WidgetRTC.h>

// ---------- WIFI & BLYNK ----------
char auth[] = BLYNK_AUTH_TOKEN;
char ssid[] = "ZTE_2.4G_9j4Hw2";
char pass[] = "RHrxXYLL";

// ---------- SERVO CONFIG ----------
Servo servo1;
Servo servo3;
Servo servo4;
Servo servo5;
Servo servo6;

const int SERVO1_PIN = 18;
const int SERVO3_PIN = 19;
const int SERVO4_PIN = 21;
const int SERVO5_PIN = 23;
const int SERVO6_PIN = 26;

const int TARGET_ANGLE = 85;
const int HOME_ANGLE = 0;
const int HOPPER_OPEN = 40;
const int HOPPER_CLOSE = 155;
const int SELECTOR_ANGLE = 85;
const int RECYCLE_FLIP = 140;
const int NEUTRAL_POS = 0;
const int LIFT_UP = 80;
const int LIFT_DOWN = 0;

// ---------- SENSOR CONFIG ----------
const int TRIG_PIN = 22;
const int ECHO_PIN = 25;
const int DOUT_PIN = 32;
const int CLK_PIN = 33;

float calibration_factor = 428.0;
const float DISTANCE_THRESHOLD_CM = 15.0;

HX711 scale;

// ---------- BLYNK SETUP ----------
WidgetRTC rtc;
BlynkTimer timer;


// Schedules
int morningHour = -1, morningMinute = -1;
int afternoonHour = -1, afternoonMinute = -1;
int eveningHour = -1, eveningMinute = -1;
bool morningActivated = false;
bool afternoonActivated = false;
bool eveningActivated = false;

bool manualMode = false;

// ---------- WEIGHT VARIABLES ----------
float initialWeight = 0.0;
float finalWeight = 0.0;

// ---------- CONTINUOUS WEIGHT READING ----------
unsigned long lastReadTime = 0;
const unsigned long weightUpdateInterval = 1000;

// ---------- FUNCTION DECLARATIONS ----------
void measureUltrasonic();
void measureWeight();
void checkSchedule();
void executeFeedingSequence(String label);
void manualDispenseSequence();
void servo5Write(int angle);
void liftSequence();
void flipSequence();

// ---------- SETUP ----------
void setup() {
  Serial.begin(115200);
  delay(1000);

  // Attach servos
  servo1.attach(SERVO1_PIN);
  servo3.attach(SERVO3_PIN);
  servo4.attach(SERVO4_PIN);
  servo5.attach(SERVO5_PIN);
  servo6.attach(SERVO6_PIN);

  // Initial servo positions
  servo1.write(HOME_ANGLE);
  servo3.write(NEUTRAL_POS);
  servo4.write(HOPPER_CLOSE);
  servo5Write(0);
  servo6.write(LIFT_DOWN);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  scale.begin(DOUT_PIN, CLK_PIN);
  scale.set_scale(calibration_factor);
  scale.tare();

  Blynk.begin(auth, ssid, pass);
  rtc.begin();

  timer.setInterval(1000L, measureUltrasonic);
  timer.setInterval(1000L, measureWeight);
  timer.setInterval(1000L, checkSchedule);

  Serial.println("✅ System Ready!");
}

void loop() {
  Blynk.run();
  timer.run();
}

// ---------- Recycle Servo Direction Fix ----------
void servo5Write(int angle) {
  servo5.write(180 - angle);
}

// ---------- Smooth Flip ----------
void flipSequence() {
  for (int pos = HOME_ANGLE; pos <= TARGET_ANGLE; pos++) {
    servo1.write(pos);
    delay(25);
  }
  delay(2000);
  for (int pos = TARGET_ANGLE; pos >= HOME_ANGLE; pos--) {
    servo1.write(pos);
    delay(25);
  }
}

// ---------- Smooth Lift + Selector ----------
void liftSequence() {
  for (int pos = LIFT_DOWN; pos <= LIFT_UP; pos++) {
    servo6.write(pos);
    delay(25);
  }

  for (int pos = 0; pos <= SELECTOR_ANGLE; pos++) {
    servo3.write(pos);
    delay(25);
  }
  delay(5000);

  for (int pos = SELECTOR_ANGLE; pos >= 0; pos--) {
    servo3.write(pos);
    delay(25);
  }
  delay(1000);

  for (int pos = LIFT_UP; pos >= LIFT_DOWN; pos--) {
    servo6.write(pos);
    delay(25);
  }
}

// ✅ ✅ ✅ BLYNK TIME INPUT HANDLERS ✅ ✅ ✅
BLYNK_WRITE(V3) {
  String t = param.asStr();
  morningHour = t.substring(0,2).toInt();
  morningMinute = t.substring(3,5).toInt();
}
BLYNK_WRITE(V4) {
  String t = param.asStr();
  afternoonHour = t.substring(0,2).toInt();
  afternoonMinute = t.substring(3,5).toInt();
}
BLYNK_WRITE(V5) {
  String t = param.asStr();
  eveningHour = t.substring(0,2).toInt();
  eveningMinute = t.substring(3,5).toInt();
}


// ✅ Automatic schedule checker
void checkSchedule() {
  if (year() == 1970) return;

  int hr = hour();
  int min = minute();

  // Midnight reset (repeat next day)
  if (hr == morningHour && min == morningMinute && !morningActivated) {
    executeFeedingSequence("Morning Feed");
    morningActivated = true;
  }
  if (hr == afternoonHour && min == afternoonMinute && !afternoonActivated) {
    executeFeedingSequence("Afternoon Feed");
    afternoonActivated = true;
  }
  if (hr == eveningHour && min == eveningMinute && !eveningActivated) {
    executeFeedingSequence("Evening Feed");
    eveningActivated = true;
  }

  if (min != morningMinute) morningActivated = false;
  if (min != afternoonMinute) afternoonActivated = false;
  if (min != eveningMinute) eveningActivated = false;
}

// ---------- Manual Feeder (unchanged) ----------
BLYNK_WRITE(V2) {
  if (param.asInt() == 1) {
    servo4.write(HOPPER_OPEN);
  } else {
    servo4.write(HOPPER_CLOSE);
    delay(1000);
    manualDispenseSequence();
  }
}

void manualDispenseSequence() {
  liftSequence();
  scale.set_scale(calibration_factor);
  initialWeight = scale.get_units(10);
  delay(10000);
  finalWeight = scale.get_units(10);
  Blynk.virtualWrite(V6, finalWeight);
  flipSequence();
}

// ---------- AUTO Feeding (unchanged logic) ----------
void executeFeedingSequence(String label) {
  Serial.println("🍽️ " + label);

  liftSequence();
  servo4.write(HOPPER_OPEN);
  delay(3000);
  servo4.write(HOPPER_CLOSE);

  scale.set_scale(calibration_factor);
  initialWeight = scale.get_units(10);
  delay(10000);
  finalWeight = scale.get_units(10);
  Blynk.virtualWrite(V6, finalWeight);
  Blynk.virtualWrite(V0, finalWeight);

  flipSequence();
  delay(10000);

  float halfWeight = initialWeight / 2.0;
  if (finalWeight < halfWeight) {
    servo5Write(RECYCLE_FLIP);
    delay(10000);
    servo5Write(0);
  } else {
    liftSequence();
  }
}

// ---------- Ultrasonic ----------
void measureUltrasonic() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(5);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  unsigned long duration_us = pulseIn(ECHO_PIN, HIGH, 30000);
  float distance_cm = (duration_us * 0.0343) / 2.0;
  Blynk.virtualWrite(V1, distance_cm);
}

// ---------- Continuous Weight ----------
void measureWeight() {
  if (scale.is_ready()) {
    scale.set_scale(calibration_factor);
    float currentWeight = scale.get_units(5);
    if (currentWeight < 0) currentWeight = 0;
    Blynk.virtualWrite(V0, currentWeight);
  }
}
