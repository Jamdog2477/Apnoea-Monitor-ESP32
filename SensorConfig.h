// ==== SensorConfig.h ====
#pragma once

// EDIT THESE FLAGS to select which sensors are required at boot.
// 0 = disabled (not probed, does not block boot)
// 1 = enabled (must initialize successfully or boot fails)
#define ENABLE_SENSOR_BPM 0     // MAX30102: includes BPM + SpO2
#define ENABLE_SENSOR_GY521 1
#define ENABLE_SENSOR_ECG 0     // Analogue ECG; pin must be configured

// Set to a verified ESP32 ADC1 GPIO when ECG is enabled (32-39).
#define ECG_SENSOR_ADC_PIN -1

// MAX30102 I2C pins, when ENABLE_SENSOR_BPM is 1.
#define MAX30102_SDA_PIN 21
#define MAX30102_SCL_PIN 22

#if (ENABLE_SENSOR_BPM != 0 && ENABLE_SENSOR_BPM != 1) || \
    (ENABLE_SENSOR_ECG != 0 && ENABLE_SENSOR_ECG != 1) || \
    (ENABLE_SENSOR_GY521 != 0 && ENABLE_SENSOR_GY521 != 1)
#error Sensor enable flags must be 0 or 1
#endif
