/*
  ESP32 FlySky Soccer Bot Controller - iBUS
  
  Hardware:
    ESP32-WROOM-32

    Left BTS7960:
      RPWM = GPIO21
      LPWM = GPIO19

    Right BTS7960:
      RPWM = GPIO23
      LPWM = GPIO22

    FS-iA10B iBUS SERVO -> GPIO16 (UART2 RX)

  TRANSMITTER MAPPING:

    CH1 = Right Stick X (Steering)
    CH2 = Right Stick Y (Forward / Reverse)
    CH4 = Left Stick X (Spin)

    CH5 = VRA (Balance Calibration)
    CH6 = VRB (Maximum Speed)

    CH7 = SWA (ARM / DISARM)
    CH8 = SWB (Unused)
    CH9 = SWC (Calibration Switch)

  CALIBRATION:

    SWC UP / DOWN = Normal position
    SWC MIDDLE    = Calibration mode

    1. SWC UP or DOWN.
    2. SWA ON with all sticks centered.
    3. Move SWC to MIDDLE.
    4. Current VRA position becomes zero.
    5. Drive forward and adjust VRA.
    6. VRA RIGHT = Right motor relatively stronger.
    7. Move SWC UP or DOWN to save.

  SAFETY:

    - Motors disarmed at startup.
    - iBUS timeout protection.
    - Latched failsafe on iBUS timeout.
    - Centered-stick arming.
    - Motor reversal pause.
    - Watchdog protection.
    - Receiver failsafe must be configured and tested.
*/

#include <Arduino.h>
#include <Preferences.h>
#include <esp_arduino_version.h>
#include <esp_task_wdt.h>
#include <math.h>


// =====================================================
// PIN CONFIGURATION
// =====================================================

static constexpr int PIN_L_RPWM = 21;
static constexpr int PIN_L_LPWM = 19;

static constexpr int PIN_R_RPWM = 23;
static constexpr int PIN_R_LPWM = 22;

static constexpr int PIN_IBUS_RX = 16;


// =====================================================
// IBUS CHANNEL CONFIGURATION
// =====================================================

static constexpr int CH_STEER = 1;
static constexpr int CH_FORWARD = 2;
static constexpr int CH_SPIN = 4;

static constexpr int CH_BALANCE = 5;
static constexpr int CH_SPEED = 6;

static constexpr int CH_ARM = 7;
static constexpr int CH_CAL = 9;


// =====================================================
// DIRECTION SETTINGS
// =====================================================

static constexpr bool REVERSE_STEER = false;
static constexpr bool REVERSE_FORWARD = false;
static constexpr bool REVERSE_SPIN = false;

static constexpr bool REVERSE_BALANCE_KNOB = false;


// =====================================================
// SAFETY SETTINGS
// =====================================================

static constexpr uint32_t IBUS_TIMEOUT_MS = 120;

static constexpr uint32_t SWITCH_DEBOUNCE_MS = 300;

static constexpr uint32_t DEBUG_INTERVAL_MS = 500;

static constexpr int CHANNEL_MIN_VALID = 900;
static constexpr int CHANNEL_MAX_VALID = 2100;

static constexpr int SWC_MIDDLE_MIN = 1400;
static constexpr int SWC_MIDDLE_MAX = 1600;

static constexpr int SWA_ARM_THRESHOLD = 1500;


// =====================================================
// PWM AND SPEED SETTINGS
// =====================================================

static constexpr int PWM_FREQUENCY = 20000;
static constexpr int PWM_RESOLUTION = 8;

static constexpr int PWM_MAX = 255;

static constexpr int SPEED_MIN_PWM = 70;

static constexpr int MIN_DRIVE_PWM = 35;

static constexpr float STICK_DEADBAND = 0.06f;

static constexpr float STEERING_GAIN = 0.75f;
static constexpr float SPIN_GAIN = 1.00f;


// =====================================================
// MOTOR BALANCE SETTINGS
// =====================================================

static constexpr float MAX_BALANCE_CORRECTION = 0.12f;

static constexpr int BALANCE_KNOB_DEADBAND_US = 15;

static constexpr bool CALIBRATION_STARTS_FROM_SAVED = true;

// Set true for ONE upload only to erase saved calibration.
static constexpr bool CLEAR_SAVED_BALANCE_ON_BOOT = false;


// =====================================================
// MOTOR RAMP SETTINGS
// =====================================================

static constexpr int ACCEL_STEP = 8;
static constexpr int DECEL_STEP = 16;

static constexpr uint32_t RAMP_INTERVAL_MS = 5;

static constexpr uint32_t REVERSAL_PAUSE_MS = 60;


// =====================================================
// GLOBAL VARIABLES
// =====================================================

Preferences preferences;

uint16_t channels[14] = {0};

uint8_t ibusFrame[32];

int ibusIndex = 0;

bool pwmReady = false;

bool signalValid = false;

bool armed = false;

bool armOffSeen = false;

bool failsafeLatched = true;


uint32_t lastValidIbusMs = 0;

uint32_t lastRampMs = 0;

uint32_t lastDebugMs = 0;

uint32_t lastNoSignalMsg = 0;


int targetLeft = 0;
int targetRight = 0;

int currentLeft = 0;
int currentRight = 0;


uint32_t leftHoldUntil = 0;
uint32_t rightHoldUntil = 0;


float savedBalance = 0.0f;

float activeBalance = 0.0f;

float calibrationBase = 0.0f;


int calibrationKnobCenter = 1500;


bool calibrationMode = false;

bool normalPositionSeen = false;


bool swcCandidateMiddle = false;

bool swcStableMiddle = false;

uint32_t swcCandidateSince = 0;


// =====================================================
// PWM INITIALIZATION
// =====================================================

#if ESP_ARDUINO_VERSION_MAJOR >= 3

bool initializePwm() {

  const int pins[4] = {
    PIN_L_RPWM,
    PIN_L_LPWM,
    PIN_R_RPWM,
    PIN_R_LPWM
  };

  for (int i = 0; i < 4; i++) {

    if (!ledcAttach(pins[i], PWM_FREQUENCY, PWM_RESOLUTION)) {
      return false;
    }

    ledcWrite(pins[i], 0);
  }

  return true;
}


void writePwm(int pin, int duty) {

  ledcWrite(pin, constrain(duty, 0, PWM_MAX));
}


#else

const int pwmPins[4] = {
  PIN_L_RPWM,
  PIN_L_LPWM,
  PIN_R_RPWM,
  PIN_R_LPWM
};


bool initializePwm() {

  for (int i = 0; i < 4; i++) {

    ledcSetup(i, PWM_FREQUENCY, PWM_RESOLUTION);

    ledcAttachPin(pwmPins[i], i);

    ledcWrite(i, 0);
  }

  return true;
}


void writePwm(int pin, int duty) {

  for (int i = 0; i < 4; i++) {

    if (pwmPins[i] == pin) {

      ledcWrite(i, constrain(duty, 0, PWM_MAX));

      return;
    }
  }
}

#endif


// =====================================================
// MOTOR CONTROL
// =====================================================

void setMotor(int forwardPin, int reversePin, int command) {

  command = constrain(command, -PWM_MAX, PWM_MAX);

  if (command > 0) {

    writePwm(reversePin, 0);

    writePwm(forwardPin, command);
  }

  else if (command < 0) {

    writePwm(forwardPin, 0);

    writePwm(reversePin, -command);
  }

  else {

    writePwm(forwardPin, 0);

    writePwm(reversePin, 0);
  }
}


void stopMotorsImmediately() {

  targetLeft = 0;
  targetRight = 0;

  currentLeft = 0;
  currentRight = 0;

  leftHoldUntil = 0;
  rightHoldUntil = 0;

  if (pwmReady) {

    setMotor(PIN_L_RPWM, PIN_L_LPWM, 0);

    setMotor(PIN_R_RPWM, PIN_R_LPWM, 0);
  }
}


// =====================================================
// IBUS FRAME PARSER
// =====================================================

bool parseIbusFrame() {

  while (Serial2.available() > 0) {

    const uint8_t b = static_cast<uint8_t>(Serial2.read());

    if (ibusIndex == 0) {

      if (b == 0x20) {
        ibusFrame[ibusIndex++] = b;
      }

      continue;
    }


    if (ibusIndex == 1) {

      if (b == 0x40) {

        ibusFrame[ibusIndex++] = b;
      }

      else {

        ibusIndex = (b == 0x20) ? 1 : 0;

        if (ibusIndex == 1) {
          ibusFrame[0] = 0x20;
        }
      }

      continue;
    }


    ibusFrame[ibusIndex++] = b;


    if (ibusIndex == 32) {

      ibusIndex = 0;

      uint16_t sum = 0xFFFF;

      for (int i = 0; i < 30; i++) {
        sum -= ibusFrame[i];
      }

      const uint16_t rxSum =
        static_cast<uint16_t>(ibusFrame[30]) |
        (static_cast<uint16_t>(ibusFrame[31]) << 8);


      if (sum != rxSum) {
        continue;
      }


      uint16_t cand[14];

      for (int i = 0; i < 14; i++) {

        cand[i] =
          static_cast<uint16_t>(ibusFrame[2 + i * 2]) |
          (static_cast<uint16_t>(ibusFrame[3 + i * 2]) << 8);
      }


      const int used[] = {
        CH_STEER,
        CH_FORWARD,
        CH_SPIN,
        CH_BALANCE,
        CH_SPEED,
        CH_ARM,
        CH_CAL
      };

      bool valid = true;

      for (int i = 0; i < 7; i++) {

        const uint16_t v = cand[used[i] - 1];

        if (v < CHANNEL_MIN_VALID || v > CHANNEL_MAX_VALID) {

          valid = false;

          break;
        }
      }


      if (!valid) {
        continue;
      }


      for (int i = 0; i < 14; i++) {
        channels[i] = cand[i];
      }

      lastValidIbusMs = millis();

      signalValid = true;

      return true;
    }
  }

  return false;
}


int channelValue(int n) {

  if (n < 1 || n > 14) {
    return 1500;
  }

  return channels[n - 1];
}


// =====================================================
// INPUT PROCESSING
// =====================================================

float normalizeStick(int raw, bool reverse) {

  float v = constrain(
    (raw - 1500) / 500.0f,
    -1.0f,
    1.0f
  );

  if (reverse) {
    v = -v;
  }

  if (fabsf(v) <= STICK_DEADBAND) {
    return 0.0f;
  }

  const float s = (v > 0.0f) ? 1.0f : -1.0f;

  return s * (fabsf(v) - STICK_DEADBAND)
         / (1.0f - STICK_DEADBAND);
}


bool movementSticksCentered() {

  return

    normalizeStick(
      channelValue(CH_FORWARD),
      REVERSE_FORWARD
    ) == 0.0f &&

    normalizeStick(
      channelValue(CH_STEER),
      REVERSE_STEER
    ) == 0.0f &&

    normalizeStick(
      channelValue(CH_SPIN),
      REVERSE_SPIN
    ) == 0.0f;
}


int maximumSpeedFromKnob() {

  const int raw = constrain(
    channelValue(CH_SPEED),
    1000,
    2000
  );

  return map(
    raw,
    1000,
    2000,
    SPEED_MIN_PWM,
    PWM_MAX
  );
}


bool swcIsMiddle() {

  const int v = channelValue(CH_CAL);

  return v >= SWC_MIDDLE_MIN &&
         v <= SWC_MIDDLE_MAX;
}


bool swaRequestsArm() {

  return channelValue(CH_ARM) > SWA_ARM_THRESHOLD;
}


// =====================================================
// CALIBRATION
// =====================================================

void beginCalibration() {

  calibrationMode = true;

  calibrationKnobCenter = channelValue(CH_BALANCE);

  calibrationBase =
    CALIBRATION_STARTS_FROM_SAVED
    ? savedBalance
    : 0.0f;

  activeBalance = calibrationBase;

  Serial.println(
    "CALIBRATION STARTED - drive and adjust VRA"
  );
}


void updateCalibration() {

  int diff =
    channelValue(CH_BALANCE) - calibrationKnobCenter;

  if (abs(diff) <= BALANCE_KNOB_DEADBAND_US) {
    diff = 0;
  }

  const int travel =
    (diff >= 0)
    ? (2000 - calibrationKnobCenter)
    : (calibrationKnobCenter - 1000);

  const float safeTravel =
    static_cast<float>(max(100, travel));

  float adj = constrain(
    diff / safeTravel,
    -1.0f,
    1.0f
  );

  if (REVERSE_BALANCE_KNOB) {
    adj = -adj;
  }

  activeBalance = constrain(
    calibrationBase + adj * MAX_BALANCE_CORRECTION,
    -MAX_BALANCE_CORRECTION,
    MAX_BALANCE_CORRECTION
  );
}


void saveCalibration() {

  activeBalance = constrain(
    activeBalance,
    -MAX_BALANCE_CORRECTION,
    MAX_BALANCE_CORRECTION
  );

  if (fabsf(activeBalance - savedBalance) > 0.0005f) {

    savedBalance = activeBalance;

    preferences.putFloat("balance", savedBalance);
  }

  calibrationMode = false;

  Serial.print("BALANCE SAVED: ");

  Serial.println(savedBalance, 4);
}


void cancelCalibration() {

  calibrationMode = false;

  activeBalance = savedBalance;

  Serial.println(
    "CALIBRATION CANCELLED (nothing saved)"
  );
}


void handleCalibrationSwitch() {

  const uint32_t now = millis();

  const bool middleNow = swcIsMiddle();


  if (middleNow != swcCandidateMiddle) {

    swcCandidateMiddle = middleNow;

    swcCandidateSince = now;
  }


  if (
    (now - swcCandidateSince) >= SWITCH_DEBOUNCE_MS &&
    swcStableMiddle != swcCandidateMiddle
  ) {

    swcStableMiddle = swcCandidateMiddle;


    if (swcStableMiddle) {

      if (!calibrationMode) {

        if (
          normalPositionSeen &&
          armed &&
          movementSticksCentered()
        ) {

          beginCalibration();
        }

        else {

          Serial.println(
            "CALIBRATION NOT STARTED: "
            "arm robot and center sticks first."
          );
        }
      }
    }

    else {

      normalPositionSeen = true;

      if (calibrationMode) {
        saveCalibration();
      }
    }
  }


  if (!middleNow && !swcStableMiddle) {
    normalPositionSeen = true;
  }


  if (calibrationMode) {

    if (!armed) {
      cancelCalibration();
    }

    else {
      updateCalibration();
    }
  }

  else {

    activeBalance = savedBalance;
  }
}


// =====================================================
// ARM / DISARM
// =====================================================

void handleArmSwitch() {

  if (!swaRequestsArm()) {

    armOffSeen = true;

    armed = false;

    if (calibrationMode) {
      cancelCalibration();
    }

    stopMotorsImmediately();

    return;
  }


  if (
    !armed &&
    armOffSeen &&
    !failsafeLatched &&
    movementSticksCentered()
  ) {

    armed = true;

    Serial.println("MOTORS ARMED");
  }
}


// =====================================================
// MOTOR MIXING
// =====================================================

int applyMinimumDrive(float command, int maximumPwm) {

  const int pwm =
    static_cast<int>(roundf(command * maximumPwm));

  if (pwm == 0) {
    return 0;
  }

  const int mag = max(
    abs(pwm),
    min(MIN_DRIVE_PWM, maximumPwm)
  );

  return (pwm < 0) ? -mag : mag;
}


void calculateMovement() {

  const float forward = normalizeStick(
    channelValue(CH_FORWARD),
    REVERSE_FORWARD
  );

  const float steering =
    normalizeStick(
      channelValue(CH_STEER),
      REVERSE_STEER
    ) * STEERING_GAIN;

  const float spin =
    normalizeStick(
      channelValue(CH_SPIN),
      REVERSE_SPIN
    ) * SPIN_GAIN;


  // Balance affects only forward/backward motion.

  float leftGain = 1.0f;

  float rightGain = 1.0f;


  if (activeBalance > 0.0f) {

    leftGain = 1.0f - activeBalance;
  }

  else if (activeBalance < 0.0f) {

    rightGain = 1.0f + activeBalance;
  }


  float leftCmd =
    forward * leftGain + steering + spin;

  float rightCmd =
    forward * rightGain - steering - spin;


  const float largest = fmaxf(
    fabsf(leftCmd),
    fabsf(rightCmd)
  );


  if (largest > 1.0f) {

    leftCmd /= largest;

    rightCmd /= largest;
  }


  const int maxPwm = maximumSpeedFromKnob();


  targetLeft = constrain(
    applyMinimumDrive(leftCmd, maxPwm),
    -PWM_MAX,
    PWM_MAX
  );

  targetRight = constrain(
    applyMinimumDrive(rightCmd, maxPwm),
    -PWM_MAX,
    PWM_MAX
  );
}


// =====================================================
// MOTOR RAMP AND REVERSAL PROTECTION
// =====================================================

int moveToward(int current, int target) {

  if (current == target) {
    return current;
  }

  const bool sameDirOrStart =
    (current == 0) ||
    ((current > 0) == (target > 0));

  const bool accelerating =
    abs(target) > abs(current) &&
    sameDirOrStart;

  const int step =
    accelerating ? ACCEL_STEP : DECEL_STEP;


  if (target > current) {

    return min(current + step, target);
  }

  return max(current - step, target);
}


int updateOneSide(
  int current,
  int target,
  uint32_t &holdUntil,
  uint32_t now
) {

  if (static_cast<int32_t>(now - holdUntil) < 0) {
    return 0;
  }


  const bool opposite =
    current != 0 &&
    target != 0 &&
    ((current > 0) != (target > 0));


  if (opposite) {
    target = 0;
  }


  const int next = moveToward(current, target);


  if (opposite && next == 0) {

    holdUntil = now + REVERSAL_PAUSE_MS;
  }

  return next;
}


void updateMotors() {

  if (!pwmReady) {
    return;
  }

  if (!armed || !signalValid) {

    stopMotorsImmediately();

    return;
  }


  const uint32_t now = millis();

  if (now - lastRampMs < RAMP_INTERVAL_MS) {
    return;
  }

  lastRampMs = now;


  currentLeft = updateOneSide(
    currentLeft,
    targetLeft,
    leftHoldUntil,
    now
  );

  currentRight = updateOneSide(
    currentRight,
    targetRight,
    rightHoldUntil,
    now
  );


  setMotor(
    PIN_L_RPWM,
    PIN_L_LPWM,
    currentLeft
  );

  setMotor(
    PIN_R_RPWM,
    PIN_R_LPWM,
    currentRight
  );
}


// =====================================================
// FAILSAFE
// =====================================================

void enterFailsafe(const char *reason) {

  if (signalValid || armed) {

    Serial.print("FAILSAFE: ");

    Serial.println(reason);
  }

  signalValid = false;

  armed = false;

  armOffSeen = false;

  failsafeLatched = true;


  calibrationMode = false;

  activeBalance = savedBalance;

  normalPositionSeen = false;


  swcCandidateMiddle = false;

  swcStableMiddle = false;

  swcCandidateSince = millis();


  stopMotorsImmediately();
}


// =====================================================
// DEBUG
// =====================================================

void printDebug() {

  const uint32_t now = millis();

  if (now - lastDebugMs < DEBUG_INTERVAL_MS) {
    return;
  }

  lastDebugMs = now;


  Serial.printf(

    "CH1:%d CH2:%d CH4:%d CH5:%d CH6:%d CH7:%d CH9:%d "
    "| ARM:%d CAL:%d BAL:%.3f SAVED:%.3f L:%d R:%d\n",

    channelValue(1),
    channelValue(2),
    channelValue(4),
    channelValue(5),
    channelValue(6),
    channelValue(7),
    channelValue(9),

    armed,
    calibrationMode,

    activeBalance,
    savedBalance,

    currentLeft,
    currentRight
  );
}


// =====================================================
// WATCHDOG
// =====================================================

void initializeWatchdog() {

  #if ESP_ARDUINO_VERSION_MAJOR >= 3

  esp_task_wdt_config_t config = {};

  config.timeout_ms = 1000;

  config.idle_core_mask = 0;

  config.trigger_panic = true;


  esp_err_t result = esp_task_wdt_init(&config);

  if (result == ESP_ERR_INVALID_STATE) {

    esp_task_wdt_reconfigure(&config);
  }

  #else

  esp_task_wdt_init(1, true);

  #endif


  esp_task_wdt_add(NULL);
}


// =====================================================
// SETUP
// =====================================================

void setup() {

  Serial.begin(115200);

  delay(400);


  Serial.println();

  Serial.println("ESP32 FLYSKY SOCCER BOT - iBUS");

  Serial.println("SWC Calibration Version");

  Serial.println(
    "Starting safely: motors DISARMED."
  );


  Serial2.begin(
    115200,
    SERIAL_8N1,
    PIN_IBUS_RX,
    -1
  );


  pwmReady = initializePwm();


  if (!pwmReady) {

    Serial.println(
      "ERROR: PWM init failed. Motors disabled."
    );

    return;
  }


  stopMotorsImmediately();


  preferences.begin("soccerbot", false);


  if (CLEAR_SAVED_BALANCE_ON_BOOT) {

    preferences.putFloat("balance", 0.0f);
  }


  savedBalance = constrain(

    preferences.getFloat("balance", 0.0f),

    -MAX_BALANCE_CORRECTION,

    MAX_BALANCE_CORRECTION
  );


  activeBalance = savedBalance;


  initializeWatchdog();


  armed = false;

  armOffSeen = false;

  failsafeLatched = true;


  signalValid = false;

  lastValidIbusMs = millis();


  Serial.print("Saved balance: ");

  Serial.println(savedBalance, 4);


  Serial.println(
    "Waiting for valid iBUS frames and SWA OFF..."
  );
}


// =====================================================
// MAIN LOOP
// =====================================================

void loop() {

  if (!pwmReady) {

    delay(10);

    return;
  }


  esp_task_wdt_reset();


  parseIbusFrame();


  const uint32_t now = millis();


  // iBUS signal timeout protection.

  if (
    !signalValid ||
    (now - lastValidIbusMs > IBUS_TIMEOUT_MS)
  ) {

    enterFailsafe("iBUS frame timeout");


    if (now - lastNoSignalMsg > 2000) {

      lastNoSignalMsg = now;

      Serial.println(
        "NO iBUS SIGNAL - check receiver, wiring and transmitter."
      );
    }

    delay(1);

    return;
  }


  printDebug();


  // After signal return, SWA must be OFF first.

  if (failsafeLatched) {

    stopMotorsImmediately();


    if (!swaRequestsArm()) {

      armOffSeen = true;

      failsafeLatched = false;

      Serial.println(
        "Failsafe cleared. Turn SWA ON to arm."
      );
    }

    delay(1);

    return;
  }


  // Arm / Disarm control.

  handleArmSwitch();


  if (!armed) {

    stopMotorsImmediately();
  }


  // SWC calibration switch control.

  handleCalibrationSwitch();


  // Calculate motor commands.

  if (armed) {

    calculateMovement();
  }

  else {

    targetLeft = 0;

    targetRight = 0;
  }


  // Smooth motor output.

  updateMotors();


  delay(1);
}
