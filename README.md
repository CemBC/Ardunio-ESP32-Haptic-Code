# ESP32 Haptic Control Code

Embedded software for the **Digital Touch** haptic prototype. The project controls vibration profiles through an ESP32-based hardware system.

> Repository name note: the current repository name contains the spelling `Ardunio`; the platform used by the project is Arduino-compatible ESP32 hardware.

## Hardware Context

- ESP32 microcontroller
- Bluetooth Low Energy communication
- PWM-based haptic signal generation
- DRV8662EVM high-voltage piezo driver
- Piezoelectric actuator

## Responsibilities

- Receive commands through BLE
- Select material-specific haptic profiles
- Generate PWM output
- Control timing and vibration patterns
- Support communication with the mobile application

## Technologies

- Arduino framework
- C/C++
- ESP32
- Bluetooth Low Energy
- PWM

## Safety

The haptic prototype includes a high-voltage piezo driver stage. Hardware should only be operated with the driver and electrical connections properly enclosed and insulated.

## Author

**Cem Başar Ceylani**

- GitHub: [CemBC](https://github.com/CemBC)
- Portfolio: [cembc.github.io/CemBasarCeylani](https://cembc.github.io/CemBasarCeylani)
