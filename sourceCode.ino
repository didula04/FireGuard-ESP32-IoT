
// =====================================================
// FIRE GUARD - CHWP
// ESP32 + Blynk IoT
// MQ2 + BME280 + AMG8833
// Academic Prototype
// =====================================================

// ================= BLYNK CONFIGURATION ================

#define BLYNK_TEMPLATE_ID "YOUR_TEMPLATE_ID"
#define BLYNK_TEMPLATE_NAME "Fire Guard"
#define BLYNK_AUTH_TOKEN "YOUR_AUTH_TOKEN"
#define BLYNK_PRINT Serial

// ================= LIBRARIES ==========================

#include <WiFi.h>
#include <Wire.h>
#include <BlynkSimpleEsp32_SSL.h>
#include <Adafruit_AMG88xx.h>
#include <Adafruit_BME280.h>
#include <math.h>

// ================= WIFI CONFIGURATION =================

const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// ================= PIN DEFINITIONS ====================

#define MQ2_PIN 34

#define BUZZER_PIN 19
#define STROBE_LED_PIN 18

#define RGB_RED_PIN 16
#define RGB_GREEN_PIN 17
#define RGB_BLUE_PIN 4

#define SDA_PIN 21
#define SCL_PIN 22

// ================= EXISTING THRESHOLDS ================
// Original prototype firmware settings.
// Not certified fire safety thresholds.

const int SMOKE_THRESHOLD = 1800;
const float TEMP_THRESHOLD = 45.0;
const float THERMAL_THRESHOLD = 50.0;

// ================= SENSOR OBJECTS =====================

Adafruit_AMG88xx amg;
Adafruit_BME280 bme;

BlynkTimer timer;

bool bmeAvailable = false;
bool amgAvailable = false;

// ================= SYSTEM STATES ======================

enum SystemState {
  STATE_INITIALIZING,
  STATE_NORMAL,
  STATE_ATTENTION,
  STATE_CRITICAL,
  STATE_SENSOR_FAULT
};

// ================= SENSOR DATA ========================

struct SensorData {

  int smoke;

  float ambient;

  float pixels[64];

  float thermalMin;
  float thermalMax;
  float thermalAvg;

  bool bmeValid;
  bool amgValid;
  bool ready;

  unsigned long sampledAt;

  SystemState state;
};

SensorData sharedData = {};

SemaphoreHandle_t dataMutex = NULL;

// ================= CONNECTION TIMING ==================

unsigned long lastBlynkAttempt = 0;

const unsigned long RECONNECT_INTERVAL = 10000;

// ================= SYSTEM STATE TEXT ==================

const char* stateText(SystemState state) {

  switch (state) {

    case STATE_NORMAL:
      return "NORMAL";

    case STATE_ATTENTION:
      return "ATTENTION";

    case STATE_CRITICAL:
      return "CRITICAL";

    case STATE_SENSOR_FAULT:
      return "SENSOR FAULT";

    default:
      return "INITIALIZING";
  }
}

// ================= SENSOR STATUS TEXT =================

const char* limitStatus(
  float value,
  float threshold
) {

  if (value > threshold) {
    return "ABOVE LIMIT";
  }

  return "BELOW LIMIT";
}

// ================= RGB CONTROL ========================

void setRGBColor(bool red, bool green, bool blue) {

  digitalWrite(
    RGB_RED_PIN,
    red ? HIGH : LOW
  );

  digitalWrite(
    RGB_GREEN_PIN,
    green ? HIGH : LOW
  );

  digitalWrite(
    RGB_BLUE_PIN,
    blue ? HIGH : LOW
  );
}

// ================= SENSOR SNAPSHOT ====================

bool getSnapshot(SensorData &sample) {

  if (dataMutex == NULL) {
    return false;
  }

  if (
    xSemaphoreTake(
      dataMutex,
      pdMS_TO_TICKS(100)
    ) != pdTRUE
  ) {
    return false;
  }

  sample = sharedData;

  xSemaphoreGive(dataMutex);

  return sample.ready;
}

// ================= SENSOR READING TASK ================

void TaskSensorRead(void* parameter) {

  for (;;) {

    SensorData sample = {};

    // ----------- MQ2 SMOKE SENSOR -----------

    sample.smoke = analogRead(MQ2_PIN);

    // ----------- BME280 TEMPERATURE ---------

    sample.bmeValid = bmeAvailable;

    if (bmeAvailable) {

      sample.ambient = bme.readTemperature();

      sample.bmeValid =
        isfinite(sample.ambient);
    }

    // ----------- AMG8833 THERMAL ARRAY ------

    sample.amgValid = amgAvailable;

    if (amgAvailable) {

      amg.readPixels(sample.pixels);

      sample.thermalMin = sample.pixels[0];
      sample.thermalMax = sample.pixels[0];

      float total = 0.0;

      for (int i = 0; i < 64; i++) {

        float temperature = sample.pixels[i];

        if (!isfinite(temperature)) {

          sample.amgValid = false;
          break;
        }

        if (temperature < sample.thermalMin) {

          sample.thermalMin = temperature;
        }

        if (temperature > sample.thermalMax) {

          sample.thermalMax = temperature;
        }

        total += temperature;
      }

      if (sample.amgValid) {

        sample.thermalAvg = total / 64.0;
      }
    }

    // ----------- EXISTING SENSOR FUSION -----

    bool criticalGas =
      sample.smoke > SMOKE_THRESHOLD;

    bool criticalAmbient =
      sample.bmeValid &&
      sample.ambient > TEMP_THRESHOLD;

    bool criticalThermal =
      sample.amgValid &&
      sample.thermalMax > THERMAL_THRESHOLD;

    bool criticalHeat =
      criticalAmbient || criticalThermal;

    if (criticalGas && criticalHeat) {

      sample.state = STATE_CRITICAL;

    } else if (
      !sample.bmeValid ||
      !sample.amgValid
    ) {

      sample.state = STATE_SENSOR_FAULT;

    } else if (
      criticalGas ||
      criticalHeat
    ) {

      sample.state = STATE_ATTENTION;

    } else {

      sample.state = STATE_NORMAL;
    }

    sample.ready = true;
    sample.sampledAt = millis();

    // ----------- UPDATE SHARED DATA ---------

    if (
      xSemaphoreTake(
        dataMutex,
        portMAX_DELAY
      ) == pdTRUE
    ) {

      sharedData = sample;

      xSemaphoreGive(dataMutex);
    }

    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

// ================= LOCAL INDICATOR TASK ===============

void TaskAlarmAndState(void* parameter) {

  SystemState previousState =
    STATE_INITIALIZING;

  bool strobeState = false;

  for (;;) {

    SensorData sample;

    if (!getSnapshot(sample)) {

      setRGBColor(false, false, true);

      vTaskDelay(pdMS_TO_TICKS(100));

      continue;
    }

    SystemState currentState = sample.state;

    if (millis() - sample.sampledAt > 2000) {

      currentState = STATE_SENSOR_FAULT;
    }

    switch (currentState) {

      // NORMAL CONDITION

      case STATE_NORMAL:

        setRGBColor(false, true, false);

        digitalWrite(BUZZER_PIN, LOW);
        digitalWrite(STROBE_LED_PIN, LOW);

        strobeState = false;

        break;

      // ATTENTION CONDITION

      case STATE_ATTENTION:

        setRGBColor(true, true, false);

        digitalWrite(BUZZER_PIN, LOW);
        digitalWrite(STROBE_LED_PIN, LOW);

        strobeState = false;

        break;

      // CRITICAL CONDITION

      case STATE_CRITICAL:

        setRGBColor(true, false, false);

        digitalWrite(BUZZER_PIN, HIGH);

        strobeState = !strobeState;

        digitalWrite(
          STROBE_LED_PIN,
          strobeState ? HIGH : LOW
        );

        break;

      // SENSOR FAULT CONDITION

      case STATE_SENSOR_FAULT:

        setRGBColor(false, false, true);

        // Preserve existing alarm output state
        // during a detected sensor fault.

        break;

      // INITIALIZING CONDITION

      default:

        setRGBColor(false, false, true);

        break;
    }

    if (previousState != currentState) {

      Serial.print("System State: ");

      Serial.println(
        stateText(currentState)
      );
    }

    previousState = currentState;

    vTaskDelay(pdMS_TO_TICKS(300));
  }
}

// ================= BLYNK THRESHOLDS ===================

void sendThresholds() {

  if (!Blynk.connected()) return;

  // Default thresholds

  Blynk.virtualWrite(V7, SMOKE_THRESHOLD);
  Blynk.virtualWrite(V8, TEMP_THRESHOLD);
  Blynk.virtualWrite(V9, THERMAL_THRESHOLD);

  // Active thresholds

  Blynk.virtualWrite(V10, SMOKE_THRESHOLD);
  Blynk.virtualWrite(V11, TEMP_THRESHOLD);
  Blynk.virtualWrite(V12, THERMAL_THRESHOLD);
}

// ================= SEND LIVE SENSOR DATA ==============

void sendLiveData() {

  if (!Blynk.connected()) return;

  SensorData sample;

  if (!getSnapshot(sample)) {

    Blynk.virtualWrite(
      V6,
      "INITIALIZING"
    );

    return;
  }

  if (millis() - sample.sampledAt > 2000) {

    Blynk.virtualWrite(
      V6,
      "SENSOR DATA STALE"
    );

    Blynk.virtualWrite(V13, "UNKNOWN");
    Blynk.virtualWrite(V14, "UNKNOWN");
    Blynk.virtualWrite(V16, "STALE DATA");

    return;
  }

  // V0 - Ambient temperature

  if (sample.bmeValid) {

    Blynk.virtualWrite(
      V0,
      sample.ambient
    );
  }

  // V1 - Smoke level

  Blynk.virtualWrite(
    V1,
    sample.smoke
  );

  // V2 - Smoke sensor status

  Blynk.virtualWrite(
    V2,
    limitStatus(
      sample.smoke,
      SMOKE_THRESHOLD
    )
  );

  // V3 - Thermal maximum
  // V4 - Thermal minimum
  // V5 - Thermal average

  if (sample.amgValid) {

    Blynk.virtualWrite(
      V3,
      sample.thermalMax
    );

    Blynk.virtualWrite(
      V4,
      sample.thermalMin
    );

    Blynk.virtualWrite(
      V5,
      sample.thermalAvg
    );
  }

  // V6 - Overall system status

  Blynk.virtualWrite(
    V6,
    stateText(sample.state)
  );

  // V13 - BME280 status

  if (sample.bmeValid) {

    Blynk.virtualWrite(
      V13,
      limitStatus(
        sample.ambient,
        TEMP_THRESHOLD
      )
    );

  } else {

    Blynk.virtualWrite(V13, "FAULT");
  }

  // V14 - AMG8833 status

  if (sample.amgValid) {

    Blynk.virtualWrite(
      V14,
      limitStatus(
        sample.thermalMax,
        THERMAL_THRESHOLD
      )
    );

  } else {

    Blynk.virtualWrite(V14, "FAULT");
  }

  // V16 - Diagnostic status

  String diagnostic = "MQ2: ADC READ";

  diagnostic += " | BME280: ";

  diagnostic += sample.bmeValid
    ? "AVAILABLE"
    : "FAULT";

  diagnostic += " | AMG8833: ";

  diagnostic += sample.amgValid
    ? "AVAILABLE"
    : "FAULT";

  Blynk.virtualWrite(
    V16,
    diagnostic
  );

  Serial.println(
    "Blynk sensor data transmitted"
  );
}

// ================= AMG8833 THERMAL FRAME ===============

void sendThermalFrame() {

  if (!Blynk.connected()) return;

  SensorData sample;

  if (
    !getSnapshot(sample) ||
    !sample.amgValid ||
    millis() - sample.sampledAt > 2000
  ) {

    Blynk.virtualWrite(V15, "INVALID");

    return;
  }

  String thermalCSV;

  thermalCSV.reserve(512);

  for (int i = 0; i < 64; i++) {

    thermalCSV += String(
      sample.pixels[i],
      1
    );

    if (i < 63) {

      thermalCSV += ",";
    }
  }

  // Send 64 temperatures to Blynk HTML widget

  Blynk.virtualWrite(
    V15,
    thermalCSV.c_str()
  );

  Serial.println(
    "Thermal frame transmitted"
  );
}

// ================= SERIAL MONITOR =====================

void printSensorData() {

  SensorData sample;

  if (!getSnapshot(sample)) return;

  Serial.println();
  Serial.println("==========================");

  Serial.print("System Status: ");

  if (millis() - sample.sampledAt > 2000) {

    Serial.println("SENSOR DATA STALE");

    return;
  }

  Serial.println(stateText(sample.state));

  Serial.print("Smoke ADC: ");
  Serial.println(sample.smoke);

  Serial.print("Ambient Temperature: ");

  if (sample.bmeValid) {

    Serial.print(sample.ambient, 1);
    Serial.println(" C");

  } else {

    Serial.println("BME280 FAULT");
  }

  if (sample.amgValid) {

    Serial.print("Thermal Maximum: ");
    Serial.println(sample.thermalMax, 1);

    Serial.print("Thermal Minimum: ");
    Serial.println(sample.thermalMin, 1);

    Serial.print("Thermal Average: ");
    Serial.println(sample.thermalAvg, 1);

  } else {

    Serial.println("AMG8833 FAULT");
  }

  Serial.print("WiFi Status: ");

  Serial.println(
    WiFi.status() == WL_CONNECTED
      ? "CONNECTED"
      : "DISCONNECTED"
  );

  Serial.print("Blynk Status: ");

  Serial.println(
    Blynk.connected()
      ? "CONNECTED"
      : "DISCONNECTED"
  );

  Serial.println("==========================");
}

// ================= BLYNK CONNECTED ====================

BLYNK_CONNECTED() {

  Serial.println("Blynk Cloud Connected");

  sendThresholds();
}

// ================= SETUP ==============================

void setup() {

  Serial.begin(115200);

  Serial.println();
  Serial.println("FIRE GUARD STARTING...");

  // ----------- GPIO INITIALIZATION --------

  pinMode(MQ2_PIN, INPUT);

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(STROBE_LED_PIN, OUTPUT);

  pinMode(RGB_RED_PIN, OUTPUT);
  pinMode(RGB_GREEN_PIN, OUTPUT);
  pinMode(RGB_BLUE_PIN, OUTPUT);

  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(STROBE_LED_PIN, LOW);

  setRGBColor(false, false, true);

  analogReadResolution(12);

  // ----------- I2C INITIALIZATION ---------

  Wire.begin(SDA_PIN, SCL_PIN);

  // ----------- AMG8833 INITIALIZATION -----

  amgAvailable = amg.begin(0x69);

  Serial.println(
    amgAvailable
      ? "AMG8833 detected"
      : "AMG8833 not found"
  );

  // ----------- BME280 INITIALIZATION ------

  bmeAvailable = bme.begin(0x76);

  Serial.println(
    bmeAvailable
      ? "BME280 detected"
      : "BME280 not found"
  );

  // ----------- FREERTOS MUTEX -------------

  dataMutex = xSemaphoreCreateMutex();

  if (dataMutex == NULL) {

    Serial.println("Mutex creation failed");

    return;
  }

  sharedData.state = STATE_INITIALIZING;

  // ----------- SENSOR TASK ----------------

  BaseType_t sensorResult =
    xTaskCreatePinnedToCore(

      TaskSensorRead,
      "SensorRead",
      4096,
      NULL,
      2,
      NULL,
      0
    );

  // ----------- LOCAL INDICATOR TASK -------

  BaseType_t alarmResult =
    xTaskCreatePinnedToCore(

      TaskAlarmAndState,
      "AlarmState",
      4096,
      NULL,
      2,
      NULL,
      1
    );

  if (
    sensorResult != pdPASS ||
    alarmResult != pdPASS
  ) {

    Serial.println("Task creation failed");

    setRGBColor(false, false, true);

    return;
  }

  // ----------- WIFI CONNECTION ------------

  WiFi.mode(WIFI_STA);

  WiFi.setAutoReconnect(true);

  WiFi.begin(
    WIFI_SSID,
    WIFI_PASSWORD
  );

  // ----------- BLYNK CONFIGURATION --------

  Blynk.config(BLYNK_AUTH_TOKEN);

  // ----------- TIMERS ---------------------

  timer.setInterval(
    10000L,
    sendLiveData
  );

  timer.setInterval(
    5000L,
    sendThermalFrame
  );

  timer.setInterval(
    5000L,
    printSensorData
  );

  Serial.println("Fire Guard Prototype Started");
}

// ================= MAIN LOOP ==========================

void loop() {

  if (dataMutex == NULL) {

    delay(1000);

    return;
  }

  if (WiFi.status() == WL_CONNECTED) {

    if (!Blynk.connected()) {

      unsigned long now = millis();

      if (
        now - lastBlynkAttempt
        >= RECONNECT_INTERVAL
      ) {

        lastBlynkAttempt = now;

        Serial.println(
          "Connecting to Blynk..."
        );

        Blynk.connect(1000);
      }
    }

    if (Blynk.connected()) {

      Blynk.run();
    }
  }

  timer.run();

  delay(10);
}

// ================= END OF PROGRAM =====================
