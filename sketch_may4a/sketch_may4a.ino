#include <Arduino.h>
#include <math.h>

#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>


static const int PWM_PIN  = 25;
static const int PWM_FREQ = 25000;
static const int PWM_RES  = 8;

static const uint32_t UPDATE_HZ = 12000;
static const uint32_t TICK_US   = 1000000UL / UPDATE_HZ;
static uint32_t nextTickUs = 0;


static const char* DEVICE_NAME  = "Haptic_Fabric_ESP32";
static const char* SERVICE_UUID = "4fafc201-1fb5-459e-8fcc-c5c9c331914b";
static const char* CHAR_UUID    = "beb5483e-36e1-4688-b7f5-ea07361b26a8";

static BLECharacteristic* gCmdChar = nullptr;


struct Mode {
  const char* name;

  float baseFreqHz;
  float baseAmp;
  float roughness;
  float jitter;
  float tremoloHz;

  float slipChance;
  float slipStrength;
};

static Mode modes[] = {
  {"IPEK",  95.0f, 0.45f, 0.06f, 0.03f, 0.9f,  0.002f, 0.20f},

  {"PAMUK", 82.0f, 0.55f, 0.14f, 0.06f, 1.2f,  0.008f, 0.30f},

  {"KOT",   60.0f, 0.70f, 0.34f, 0.18f, 2.0f,  0.040f, 0.75f},
  
  {"YUN",   70.0f, 0.65f, 0.24f, 0.10f, 1.6f,  0.020f, 0.55f},
};

static const int MODE_IPEK  = 0;
static const int MODE_PAMUK = 1;
static const int MODE_KOT   = 2;
static const int MODE_YUN   = 3;


struct Preset {
  const char* presetName;
  int modeIndex;
  float ampScale;
  const char* drvMode;
};

static Preset presets[] = {
  {"IPEK_M6",  MODE_IPEK,  0.40f, "DRV Mode 6"},
  {"PAMUK_M6", MODE_PAMUK, 0.47f, "DRV Mode 6"},
  {"KOT_M6",   MODE_KOT,   0.43f, "DRV Mode 6"},
  {"YUN_M6",   MODE_YUN,   0.37f, "DRV Mode 6"},
};

static const int PRESET_COUNT = sizeof(presets) / sizeof(presets[0]);
static int currentPreset = 0;
static bool outputEnabled = false;


static float phaseBase = 0.0f;
static float phaseTrem = 0.0f;


static float noiseLP = 0.0f;


static float slipEnv = 0.0f;
static float slipKick = 0.0f;

static inline uint8_t clampDuty(int v) {
  if (v < 0) return 0;
  if (v > 255) return 255;
  return (uint8_t)v;
}

static inline float frand01() {
  return (float)random(0, 10000) / 10000.0f;
}

void resetState() {
  phaseBase = 0.0f;
  phaseTrem = 0.0f;
  noiseLP   = 0.0f;
  slipEnv   = 0.0f;
  slipKick  = 0.0f;
}

float getPresetAmp() {
  Preset &P = presets[currentPreset];
  Mode &M = modes[P.modeIndex];
  return M.baseAmp * P.ampScale;
}

void printCurrentPreset() {
  Preset &P = presets[currentPreset];
  Mode &M = modes[P.modeIndex];

  Serial.println();

  Serial.print("Preset   : ");
  Serial.println(P.presetName);

  Serial.print("Fabric   : ");
  Serial.println(M.name);

  Serial.print("DRV Mode : ");
  Serial.println(P.drvMode);

  Serial.print("Scale    : ");
  Serial.println(P.ampScale, 2);

  Serial.print("BaseAmp  : ");
  Serial.println(M.baseAmp, 3);

  Serial.print("FinalAmp : ");
  Serial.println(getPresetAmp(), 3);
}

void printHelp() {
  Serial.println();
  Serial.println("Mode 6 only:");
  Serial.println("1 = IPEK_M6");
  Serial.println("2 = PAMUK_M6");
  Serial.println("3 = KOT_M6");
  Serial.println("4 = YUN_M6");

  Serial.println();
  Serial.println("0 = mute");
  Serial.println("u = unmute");
  Serial.println("h = help");

  printCurrentPreset();
}

void selectPreset(int idx) {
  if (idx < 0 || idx >= PRESET_COUNT) return;

  currentPreset = idx;
  resetState();
  printCurrentPreset();
}


void handleCommandChar(char c) {
  Serial.print("Gelen command: [");
  Serial.print(c);
  Serial.println("]");

  Serial.print("ASCII: ");
  Serial.println((int)c);

  switch (c) {
    case '1':
      selectPreset(0); 
      break;

    case '2':
      selectPreset(1); 
      break;

    case '3':
      selectPreset(2); 
      break;

    case '4':
      selectPreset(3); 
      break;

    case '0':
      outputEnabled = false;
      ledcWrite(PWM_PIN, 128);
      Serial.println("Output muted.");
      break;

    case 'u':
    case 'U':
      outputEnabled = true;
      Serial.println("Output enabled.");
      printCurrentPreset();
      break;

    case 'h':
    case 'H':
      printHelp();
      break;

    default:
      Serial.println("Bilinmeyen command geldi!");
      break;
  }
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();

    if (c == '\r' || c == '\n') continue;

    handleCommandChar(c);
  }
}


class CmdCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pCharacteristic) override {
    String value = pCharacteristic->getValue();

    if (value.length() == 0) return;

    Serial.print("BLE raw data: ");
    Serial.println(value);

    for (int i = 0; i < value.length(); i++) {
      char c = value[i];

      if (c == '\r' || c == '\n') continue;

      handleCommandChar(c);
    }
  }
};

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) override {
    Serial.println("BLE client connected.");

    outputEnabled = true;  
    resetState();
  }

  void onDisconnect(BLEServer* pServer) override {
    Serial.println("BLE client disconnected. Restart advertising...");

    outputEnabled = false;  
    ledcWrite(PWM_PIN, 128);
    resetState();

    BLEDevice::startAdvertising();
  }
};

void setupBLE() {
  BLEDevice::init(DEVICE_NAME);

  BLEServer* pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCallbacks());

  BLEService* pService = pServer->createService(SERVICE_UUID);

  gCmdChar = pService->createCharacteristic(
    CHAR_UUID,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );

  gCmdChar->setCallbacks(new CmdCallbacks());

  pService->start();

  BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();

  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06);
  pAdvertising->setMinPreferred(0x12);

  BLEDevice::startAdvertising();

  Serial.println("BLE advertising started.");

  Serial.print("Device name: ");
  Serial.println(DEVICE_NAME);

  Serial.print("Service UUID: ");
  Serial.println(SERVICE_UUID);

  Serial.print("Char UUID: ");
  Serial.println(CHAR_UUID);
}

void setup() {
  pinMode(2, OUTPUT);

  digitalWrite(2, HIGH);
  delay(200);
  digitalWrite(2, LOW);
  delay(200);

  digitalWrite(2, HIGH);
  delay(200);
  digitalWrite(2, LOW);

  Serial.begin(115200);
  delay(300);

  ledcAttach(PWM_PIN, PWM_FREQ, PWM_RES);
  ledcWrite(PWM_PIN, 128);

  randomSeed(esp_random());

  Serial.println("DRV8662 Fabric Preset Engine - Texture On / Tremolo Off");

  printHelp();

  setupBLE();

  nextTickUs = micros();
}

void loop() {
  handleSerial();

  if (!outputEnabled) {
    return;
  }

  uint32_t nowUs = micros();

  if ((int32_t)(nowUs - nextTickUs) < 0) {
    return;
  }

  nextTickUs += TICK_US;

  Preset &P = presets[currentPreset];
  Mode &M = modes[P.modeIndex];

  float trem = 1.0f;

 
  float rawN = (frand01() * 2.0f - 1.0f);
  noiseLP = 0.90f * noiseLP + 0.10f * rawN;


  float jitterHz = noiseLP * M.jitter * 6.0f;
  float freq = M.baseFreqHz + jitterHz;

 
  if (frand01() < M.slipChance) {
    slipKick = (frand01() < 0.5f ? -1.0f : 1.0f) * M.slipStrength;
    slipEnv = 1.0f;
  }

  slipEnv *= 0.88f;
  float slip = slipKick * slipEnv;

 
  phaseBase += (2.0f * PI * freq) / UPDATE_HZ;

  if (phaseBase > 2.0f * PI) {
    phaseBase -= 2.0f * PI;
  }


  float amp = getPresetAmp() * trem;

  if (amp > 0.95f) {
    amp = 0.95f;
  }

  float noiseAM = 1.0f + (noiseLP * M.roughness * 0.45f);

  float sig = (sinf(phaseBase) * amp * noiseAM) + (slip * 0.55f);

  int duty = 128 + (int)(sig * 127.0f);

  ledcWrite(PWM_PIN, clampDuty(duty));
}