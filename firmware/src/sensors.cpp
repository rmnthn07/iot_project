#include "sensors.h"

#include <DHT.h>

#include "config.h"

namespace {
DHT dht(config::kDhtPin, ROOM_GUARDIAN_DHT_TYPE);
SensorReadings readings;
uint32_t lastFastSampleMs = 0;
uint32_t lastDhtSampleMs = 0;
uint32_t lastDistanceStartMs = 0;
bool fastSampleStarted = false;
bool dhtSampleStarted = false;
bool distanceSampleStarted = false;

enum class EchoState : uint8_t { Idle, TriggerHigh, WaitForRise, WaitForFall };
EchoState echoState = EchoState::Idle;
uint32_t triggerStartedUs = 0;
uint32_t echoWaitStartedUs = 0;
uint32_t echoPulseStartedUs = 0;

float convertLdrToBrightness(uint16_t raw) {
  const float dark = static_cast<float>(config::kLdrDarkAdc);
  const float bright = static_cast<float>(config::kLdrBrightAdc);
  const float pct = (static_cast<float>(raw) - dark) * 100.0F / (bright - dark);
  return constrain(pct, 0.0F, 100.0F);
}

void startDistanceMeasurement(uint32_t nowUs) {
  digitalWrite(config::kUltrasonicTriggerPin, HIGH);
  triggerStartedUs = nowUs;
  echoState = EchoState::TriggerHigh;
}

void invalidateDistance() {
  readings.distanceCm = NAN;
  readings.distanceValid = false;
  echoState = EchoState::Idle;
}

void updateDistance(uint32_t nowMs, uint32_t nowUs) {
  switch (echoState) {
    case EchoState::Idle:
      if (!distanceSampleStarted ||
          static_cast<uint32_t>(nowMs - lastDistanceStartMs) >= config::kDistanceSampleIntervalMs) {
        distanceSampleStarted = true;
        lastDistanceStartMs = nowMs;
        startDistanceMeasurement(nowUs);
      }
      break;

    case EchoState::TriggerHigh:
      if (static_cast<uint32_t>(nowUs - triggerStartedUs) >= 10U) {
        digitalWrite(config::kUltrasonicTriggerPin, LOW);
        echoWaitStartedUs = nowUs;
        echoState = EchoState::WaitForRise;
      }
      break;

    case EchoState::WaitForRise:
      if (digitalRead(config::kUltrasonicEchoPin) == HIGH) {
        echoPulseStartedUs = nowUs;
        echoState = EchoState::WaitForFall;
      } else if (static_cast<uint32_t>(nowUs - echoWaitStartedUs) >= config::kUltrasonicTimeoutUs) {
        invalidateDistance();
      }
      break;

    case EchoState::WaitForFall:
      if (digitalRead(config::kUltrasonicEchoPin) == LOW) {
        const uint32_t pulseUs = static_cast<uint32_t>(nowUs - echoPulseStartedUs);
        const float distance = static_cast<float>(pulseUs) * 0.0343F * 0.5F;
        if (distance > 0.0F && distance <= 400.0F) {
          readings.distanceCm = distance;
          readings.distanceValid = true;
        } else {
          invalidateDistance();
          return;
        }
        echoState = EchoState::Idle;
      } else if (static_cast<uint32_t>(nowUs - echoPulseStartedUs) >= config::kUltrasonicTimeoutUs) {
        invalidateDistance();
      }
      break;
  }
}
}  // namespace

void sensorsBegin() {
  pinMode(config::kLdrPin, INPUT);
  pinMode(config::kUltrasonicTriggerPin, OUTPUT);
  pinMode(config::kUltrasonicEchoPin, INPUT);
  digitalWrite(config::kUltrasonicTriggerPin, LOW);
  dht.begin();
}

void sensorsUpdate(uint32_t nowMs, uint32_t nowUs) {
  if (!fastSampleStarted || static_cast<uint32_t>(nowMs - lastFastSampleMs) >= config::kSensorSampleIntervalMs) {
    fastSampleStarted = true;
    lastFastSampleMs = nowMs;
    const int raw = analogRead(config::kLdrPin);
    if (raw >= 0 && raw <= 4095) {
      readings.brightnessPct = convertLdrToBrightness(static_cast<uint16_t>(raw));
      readings.brightnessValid = true;
    } else {
      readings.brightnessPct = NAN;
      readings.brightnessValid = false;
    }
    readings.sampledAtMs = nowMs;
  }

  if (!dhtSampleStarted || static_cast<uint32_t>(nowMs - lastDhtSampleMs) >= config::kDhtMinimumIntervalMs) {
    dhtSampleStarted = true;
    lastDhtSampleMs = nowMs;
    const float temperature = dht.readTemperature();
    const float humidity = dht.readHumidity();
    const bool valid = isfinite(temperature) && temperature >= -40.0F && temperature <= 80.0F &&
                       isfinite(humidity) && humidity >= 0.0F && humidity <= 100.0F;
    readings.dhtValid = valid;
    readings.temperatureC = valid ? temperature : NAN;
    readings.humidityPct = valid ? humidity : NAN;
  }

  updateDistance(nowMs, nowUs);
}

const SensorReadings& sensorsReadings() { return readings; }
