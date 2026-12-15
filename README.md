# Synchronous Dual-Channel Oscillometric Blood Pressure Monitor (Shared-Manifold Architecture)

[!\[License: CERN-OHL-P v2](https://img.shields.io/badge/Hardware-CERN--OHL--P%20v2-blue.svg)](./LICENSE-HARDWARE)
[!\[License: MIT](https://img.shields.io/badge/Software-MIT-green.svg)](./LICENSE-SOFTWARE)
[!\[License: CC BY 4.0](https://img.shields.io/badge/Docs-CC%20BY%204.0-lightgrey.svg)](./LICENSE-DOCS)

## Defensive Prior-Art Notice

This repository and its accompanying technical whitepaper (`whitepaper/sync\_dual\_cuff\_bp\_v1.0.0.pdf`) constitute an intentional **public-domain defensive disclosure** under 35 U.S.C. § 102(a)(1) and international patent equivalents. All hardware topologies, synchronous ADC clocking methods, pneumatic common-mode artifact cancellation algorithms, and inter-arm pulse-lag cross-correlation pipelines described herein are permanently dedicated as open prior art.

\---

## Overview

Conventional simultaneous bilateral blood pressure monitors prevent inter-cuff pneumatic interference using separate air pumps, multi-valve pneumatic isolation networks, or dual-port physical differential transducers. This open-source design replaces pneumatic isolation hardware with **synchronous single-clock digitization and real-time digital signal processing**:

1. **Shared Pneumatic Manifold:** A single micro-diaphragm pump, slow-bleed deflation valve, and normally-open (N.O.) fail-safe dump valve feed both left and right brachial cuffs through an open symmetric manifold without per-cuff intake isolation valves.
2. **Simultaneous 24-Bit Acquisition (`TI ADS131M02`):** Two atmosphere-referenced Wheatstone bridge gauge pressure sensors (`0–300 mmHg`, `3.3 V` shared excitation) connect differentially to a Texas Instruments **ADS131M02** (`CLKIN = 8.192 MHz`, `OSR = 2048` → `2,000 SPS`, `PGA = 32`, `V\_FS = ±37.5 mV`), guaranteeing zero inter-channel aperture skew.
3. **Deterministic USB Streaming \& Host DSP:** A 32-bit microcontroller captures 4-word SPI frames (`STATUS`, `CH0`, `CH1`, `CRC`) inside the `nDRDY` ISR and streams 12-byte little-endian binary frames (`0xAA55` sync + `uint16` counter + two `int32` channels) over USB CDC to **NI LabVIEW** or **Python**.
4. **Common-Mode Rejection \& Pulse-Lag Cross-Correlation:** Identical zero-phase Butterworth bandpass filters (`0.5–20 Hz`) isolate oscillometric waveforms, subtract common-mode pump/valve artifacts, compensate manifold cross-talk, and compute inter-arm pulse arrival delay (`Δτ`) via discrete cross-correlation.

\---

## Repository Structure

```text
├── whitepaper/
│   └── sync\_dual\_cuff\_bp\_v1.0.0.pdf    # Archival PDF/A defensive publication
├── firmware/
│   └── ads131m02\_usb\_packetizer.ino   # Interrupt-driven SPI-to-USB CDC streamer
├── hardware/
│   └── bom\_and\_pneumatic\_notes.md     # Sensor, AFE filter, and IEC 80601-2-30 safety specs
├── README.md
├── LICENSE-HARDWARE                   # CERN Open Hardware Licence v2 - Permissive
├── LICENSE-SOFTWARE                   # MIT License
└── LICENSE-DOCS                       # Creative Commons Attribution 4.0 International

