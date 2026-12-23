# Embedded Touchscreen Clock with Bluetooth Sync
 
A portable touchscreen clock built on an ESP-WROOM-32. It receives data over Bluetooth Low Energy (BLE) to keep the time and on-screen information current without manual input.
 
## Features
- Syncs time once per BLE connection
- Checks for BLE data every 100 ms
- TFT touchscreen interface
- Power-saving display behavior
- About 10 hours of battery life
 
## Hardware
- ESP-WROOM-32
- TFT touchscreen: [model and interface]
- Battery: [type and capacity]
- [Other parts]
 
## Wiring
| Display or touch pin | ESP32 pin |
|---|---|
| [pin] | [GPIO] |
 
## Setup
1. Clone this repository.
2. Open the project in [Arduino IDE / PlatformIO / ESP-IDF].
3. Install these libraries: [list with versions].
4. Connect the board and upload.
 
## Usage
1. Power on the clock.
2. Connect over BLE using [phone app or script].
3. Send the time in this format: [format].
 
## Troubleshooting
During hardware bring-up, a display fault was traced by checking wiring, power and signals against the datasheets. [Describe the symptom, cause and fix.]
 
## Photos
[Add a photo or short video of the clock running.]
