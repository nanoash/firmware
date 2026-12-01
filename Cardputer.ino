name: Build Cardputer Firmware

on:
  push:
    paths:
      - 'firmware/**' # Only run when firmware code changes
  workflow_dispatch: # Allows manual trigger

jobs:
  build:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v3

      - name: Install Arduino CLI
        run: |
          curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | bash -s -- -b /tmp/arduino-cli

      - name: Configure Arduino
        run: |
          /tmp/arduino-cli core update-index
          /tmp/arduino-cli core install esp32:esp32

      - name: Compile Firmware
        # This compiles the file inside the 'firmware' folder
        run: /tmp/arduino-cli compile -v -p esp32:esp32:featheresp32 firmware/

      - name: Extract BIN
        run: |
          # Copies the generated .bin file to a known location
          mkdir -p bin_output
          cp build/tmp/arduino-cli/build/*-esp32:esp32:featheresp32/Cardputer/Cardputer.ino.bin bin_output/firmware.bin

      - name: Upload Firmware Artifact
        uses: actions/upload-artifact@v3
        with:
          name: cardputer-firmware
          path: bin_output/firmware.bin
