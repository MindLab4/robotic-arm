#include <Servo.h>

Servo sBase;      // Pin 9  | 1st Knob on A0 -> Base Left/Right
Servo sShoulder;  // Pin 6  | 2nd Knob on A1 -> Forward/Back
Servo sElbow;     // Pin 5  | 3rd Knob on A2 -> ACTUAL: Gripper (119° to 180°)
Servo sGripper;   // Pin 3  | 4th Knob on A3 -> ACTUAL: Shoulder Up/Down (0° to 180°)

const int KNOB_BASE     = A0;
const int KNOB_SHOULDER = A1;
const int KNOB_ELBOW    = A2; // 3rd knob -> Gripper
const int KNOB_GRIPPER  = A3; // 4th knob -> Shoulder Up/Down

// --- HOME ANGLES ---
const float HOME_BASE_ANGLE     = 90;
const float HOME_SHOULDER_ANGLE = 90;
const float HOME_ELBOW_ANGLE    = 145;
const float HOME_GRIPPER_ANGLE  = 90;

// --- LIMITS (UNCHANGED) ---
const float BASE_MIN_ANGLE     = 25;
const float BASE_MAX_ANGLE     = 155;
const float SHOULDER_MIN_ANGLE = 0;
const float SHOULDER_MAX_ANGLE = 180;
const float ELBOW_MIN_ANGLE    = 119; // Pin 5 / A2 -> Gripper limits
const float ELBOW_MAX_ANGLE    = 180;
const float GRIPPER_MIN_ANGLE  = 0;   // Pin 3 / A3 -> Shoulder Up/Down limits
const float GRIPPER_MAX_ANGLE  = 180;

// Deadbands (UNCHANGED for normal knob mode)
const int KNOB_DEADBAND         = 15;
const int SHOULDER_DEADBAND     = 20;
const int GRIPPER_KNOB_DEADBAND = 22;
const int KNOB_RECLAIM_DEADBAND = 60; // Turn needed to override active gesture/homing

int lastKnobBase     = -1;
int lastKnobShoulder = -1;
int lastKnobElbow    = -1;
float smoothGripKnob = -1;

const int MIN_US = 544;
const int MAX_US = 2400;

// Easing speeds (UNCHANGED — lower = slower and smoother)
const float MOTION_EASING   = 0.15;
const float SHOULDER_EASING = 0.06;
const float GRIPPER_EASING  = 0.08;

// Gesture glide speeds (microseconds added per 10ms tick)
const float BASE_STEP_US     = 4.0; // Pin 9 / A0 -> Base (L/R)
const float SHOULDER_STEP_US = 3.5; // Pin 6 / A1 -> Forward/Back (F/B)
const float ELBOW_STEP_US    = 3.5; // Pin 5 / A2 -> Gripper (U/D)
const float GRIPPER_STEP_US  = 5.0; // Pin 3 / A3 -> Shoulder Up/Down (O/C)
const float HOME_STEP_US     = 2.5; // Smooth slow glide for H (~24 deg/sec, prevents tweaking)

// Max distance target can lead current position (prevents overshoot and lag)
const float BASE_MAX_LEAD     = 60.0;
const float SHOULDER_MAX_LEAD = 90.0;
const float ELBOW_MAX_LEAD    = 80.0;
const float GRIPPER_MAX_LEAD  = 95.0;

const unsigned long UPDATE_MS    = 10;
const unsigned long CMD_HOLD_MS  = 250;  // Bridges Python's 0.12s COOLDOWN smoothly
const unsigned long KNOB_LOCK_MS = 1200; // Ignores servo power-dip noise on knobs
const float DEADBAND_US = 1.5;

float angleToUs(float angle) {
  return MIN_US + (angle / 180.0) * (MAX_US - MIN_US);
}

float mapKnobToUs(int val, float minAngle, float maxAngle) {
  return angleToUs(minAngle + (val / 1023.0) * (maxAngle - minAngle));
}

int readStableAnalog(int pin) {
  analogRead(pin);        // Throwaway read clears ADC crosstalk between A0-A3
  return analogRead(pin);
}

float baseTarget     = angleToUs(HOME_BASE_ANGLE);
float shoulderTarget = angleToUs(HOME_SHOULDER_ANGLE);
float elbowTarget    = angleToUs(HOME_ELBOW_ANGLE);
float gripperTarget  = angleToUs(HOME_GRIPPER_ANGLE);

float basePos     = angleToUs(HOME_BASE_ANGLE);
float shoulderPos = angleToUs(HOME_SHOULDER_ANGLE);
float elbowPos    = angleToUs(HOME_ELBOW_ANGLE);
float gripperPos  = angleToUs(HOME_GRIPPER_ANGLE);

char activeCmd    = 0;
char lastOverride = 0;
bool homing       = false;
unsigned long lastSerialCmdTime = 0;
unsigned long lastUpdate = 0;
unsigned long lastPrint  = 0;

void updateServo(float &curr, float target, Servo &s, float easing) {
  float diff = target - curr;
  if (abs(diff) > DEADBAND_US) {
    curr += easing * diff;
    s.writeMicroseconds((int)(curr + 0.5));
  }
}

void stepServoTarget(float &target, float curr, float stepUs, float maxLeadUs, float minAngle, float maxAngle) {
  float minUs = angleToUs(minAngle);
  float maxUs = angleToUs(maxAngle);
  float next = target + stepUs;
  next = constrain(next, curr - maxLeadUs, curr + maxLeadUs);
  target = constrain(next, minUs, maxUs);
}

void stepTowardTarget(float &target, float goal, float curr, float stepUs, float maxLeadUs) {
  if (target < goal)      target = min(target + stepUs, goal);
  else if (target > goal) target = max(target - stepUs, goal);
  target = constrain(target, curr - maxLeadUs, curr + maxLeadUs);
}

void checkKnob(int pin, int &lastVal, float &target, float minAngle, float maxAngle, int deadband, bool serialActive, char knobTag) {
  int val = readStableAnalog(pin);
  int threshold = serialActive ? KNOB_RECLAIM_DEADBAND : deadband;
  if (abs(val - lastVal) > threshold) {
    lastVal = val;
    target = mapKnobToUs(val, minAngle, maxAngle);
    activeCmd = 0;
    homing = false;
    lastSerialCmdTime = 0;
    lastOverride = knobTag;
  }
}

void setup() {
  Serial.begin(9600);

  sBase.writeMicroseconds((int)basePos);
  sShoulder.writeMicroseconds((int)shoulderPos);
  sElbow.writeMicroseconds((int)elbowPos);
  sGripper.writeMicroseconds((int)gripperPos);

  sBase.attach(9, MIN_US, MAX_US);
  sShoulder.attach(6, MIN_US, MAX_US);
  sElbow.attach(5, MIN_US, MAX_US);
  sGripper.attach(3, MIN_US, MAX_US);

  lastKnobBase     = readStableAnalog(KNOB_BASE);
  lastKnobShoulder = readStableAnalog(KNOB_SHOULDER);
  lastKnobElbow    = readStableAnalog(KNOB_ELBOW);
  smoothGripKnob   = readStableAnalog(KNOB_GRIPPER);
}

void loop() {
  unsigned long now = millis();

  // 1. Read Hand Gesture Commands from Python (drains bursts, ignores \r/\n)
  while (Serial.available() > 0) {
    char cmd = Serial.read();
    if (cmd == 'H') {
      if (!homing) {
        homing = true;
        activeCmd = 0;
        lastOverride = 0;
        // Start ramp from current position so there is zero initial jump
        baseTarget     = basePos;
        shoulderTarget = shoulderPos;
        elbowTarget    = elbowPos;
        gripperTarget  = gripperPos;
      }
      lastSerialCmdTime = now;
    } else if (cmd == 'O' || cmd == 'C' || cmd == 'F' || cmd == 'B' ||
               cmd == 'L' || cmd == 'R' || cmd == 'U' || cmd == 'D') {
      homing = false;
      activeCmd = cmd;
      lastOverride = 0;
      lastSerialCmdTime = now;
    }
  }

  bool serialActive = homing || ((lastSerialCmdTime > 0) && (now - lastSerialCmdTime < KNOB_LOCK_MS));

  // 2. Read Knobs 1, 2, and 3
  checkKnob(KNOB_BASE,     lastKnobBase,     baseTarget,     BASE_MIN_ANGLE,     BASE_MAX_ANGLE,     KNOB_DEADBAND,     serialActive, '0');
  checkKnob(KNOB_SHOULDER, lastKnobShoulder, shoulderTarget, SHOULDER_MIN_ANGLE, SHOULDER_MAX_ANGLE, SHOULDER_DEADBAND, serialActive, '1');
  checkKnob(KNOB_ELBOW,    lastKnobElbow,    elbowTarget,    ELBOW_MIN_ANGLE,    ELBOW_MAX_ANGLE,    KNOB_DEADBAND,     serialActive, '2');

  // 3. Extra-Smooth Reading for 4th Knob (A3 -> Shoulder Up/Down)
  int rawGrip = readStableAnalog(KNOB_GRIPPER);
  smoothGripKnob = (smoothGripKnob * 0.90) + (rawGrip * 0.10);
  static int lastStableGrip = (int)smoothGripKnob;
  int gripThreshold = serialActive ? KNOB_RECLAIM_DEADBAND : GRIPPER_KNOB_DEADBAND;

  if (abs((int)smoothGripKnob - lastStableGrip) > gripThreshold) {
    lastStableGrip = (int)smoothGripKnob;
    gripperTarget = mapKnobToUs(lastStableGrip, GRIPPER_MIN_ANGLE, GRIPPER_MAX_ANGLE);
    activeCmd = 0;
    homing = false;
    lastSerialCmdTime = 0;
    lastOverride = '3';
  }

  // 4. Smooth 100 Hz Homing / Gesture Glide + Servo Update Loop
  if (now - lastUpdate >= UPDATE_MS) {
    lastUpdate = now;

    if (homing) {
      float goalBase     = angleToUs(HOME_BASE_ANGLE);
      float goalShoulder = angleToUs(HOME_SHOULDER_ANGLE);
      float goalElbow    = angleToUs(HOME_ELBOW_ANGLE);
      float goalGripper  = angleToUs(HOME_GRIPPER_ANGLE);

      stepTowardTarget(baseTarget,     goalBase,     basePos,     HOME_STEP_US, BASE_MAX_LEAD);
      stepTowardTarget(shoulderTarget, goalShoulder, shoulderPos, HOME_STEP_US, SHOULDER_MAX_LEAD);
      stepTowardTarget(elbowTarget,    goalElbow,    elbowPos,    HOME_STEP_US, ELBOW_MAX_LEAD);
      stepTowardTarget(gripperTarget,  goalGripper,  gripperPos,  HOME_STEP_US, GRIPPER_MAX_LEAD);

      if (abs(baseTarget     - goalBase)     < 0.5 &&
          abs(shoulderTarget - goalShoulder) < 0.5 &&
          abs(elbowTarget    - goalElbow)    < 0.5 &&
          abs(gripperTarget  - goalGripper)  < 0.5) {
        homing = false;
        lastSerialCmdTime = now; // Brief lock while servos finish settling
      }
    } else if (activeCmd != 0 && (now - lastSerialCmdTime < CMD_HOLD_MS)) {
      if      (activeCmd == 'O') stepServoTarget(gripperTarget,  gripperPos,  -GRIPPER_STEP_US,  GRIPPER_MAX_LEAD,  GRIPPER_MIN_ANGLE,  GRIPPER_MAX_ANGLE);  // Open hand -> Pin 3 / A3 (4th: Shoulder Up/Down)
      else if (activeCmd == 'C') stepServoTarget(gripperTarget,  gripperPos,   GRIPPER_STEP_US,  GRIPPER_MAX_LEAD,  GRIPPER_MIN_ANGLE,  GRIPPER_MAX_ANGLE);  // Closed fist -> Pin 3 / A3 (4th: Shoulder Up/Down)
      else if (activeCmd == 'F') stepServoTarget(shoulderTarget, shoulderPos,  SHOULDER_STEP_US, SHOULDER_MAX_LEAD, SHOULDER_MIN_ANGLE, SHOULDER_MAX_ANGLE); // Index -> Pin 6 / A1 (2nd: Forward/Back)
      else if (activeCmd == 'B') stepServoTarget(shoulderTarget, shoulderPos, -SHOULDER_STEP_US, SHOULDER_MAX_LEAD, SHOULDER_MIN_ANGLE, SHOULDER_MAX_ANGLE); // Peace -> Pin 6 / A1 (2nd: Forward/Back)
      else if (activeCmd == 'L') stepServoTarget(baseTarget,     basePos,     -BASE_STEP_US,     BASE_MAX_LEAD,     BASE_MIN_ANGLE,     BASE_MAX_ANGLE);     // 3 fingers -> Pin 9 / A0 (1st: Base Left/Right)
      else if (activeCmd == 'R') stepServoTarget(baseTarget,     basePos,      BASE_STEP_US,     BASE_MAX_LEAD,     BASE_MIN_ANGLE,     BASE_MAX_ANGLE);     // 4 fingers -> Pin 9 / A0 (1st: Base Left/Right)
      else if (activeCmd == 'U') stepServoTarget(elbowTarget,    elbowPos,     ELBOW_STEP_US,    ELBOW_MAX_LEAD,    ELBOW_MIN_ANGLE,    ELBOW_MAX_ANGLE);    // Pinky -> Pin 5 / A2 (3rd: Gripper Open)
      else if (activeCmd == 'D') stepServoTarget(elbowTarget,    elbowPos,    -ELBOW_STEP_US,    ELBOW_MAX_LEAD,    ELBOW_MIN_ANGLE,    ELBOW_MAX_ANGLE);    // L-shape -> Pin 5 / A2 (3rd: Gripper Close)
    }

    updateServo(basePos,     baseTarget,     sBase,     MOTION_EASING);
    updateServo(shoulderPos, shoulderTarget, sShoulder, SHOULDER_EASING);
    updateServo(elbowPos,    elbowTarget,    sElbow,    GRIPPER_EASING);
    updateServo(gripperPos,  gripperTarget,  sGripper,  GRIPPER_EASING);
  }

  // 5. Print Live Angles & Diagnostics to Serial Monitor (4 times per second)
  if (now - lastPrint > 250) {
    lastPrint = now;
    float shoulderAngle = (shoulderPos - MIN_US) * 180.0 / (MAX_US - MIN_US);
    float elbowAngle    = (elbowPos - MIN_US) * 180.0 / (MAX_US - MIN_US);
    float gripAngle     = (gripperPos - MIN_US) * 180.0 / (MAX_US - MIN_US);

    Serial.print("2nd/Pin6: ");
    Serial.print(shoulderAngle, 1);
    Serial.print(" | 3rd/Pin5(Grip): ");
    Serial.print(elbowAngle, 1);
    Serial.print(" | 4th/Pin3(Shldr): ");
    Serial.print(gripAngle, 1);
    Serial.print(" | CMD:");
    Serial.print(homing ? 'H' : (activeCmd ? activeCmd : '-'));
    if (lastOverride) {
      Serial.print(" | OVR:A");
      Serial.print(lastOverride);
    }
    Serial.println();
  }
}