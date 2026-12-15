# Hardware Bill of Materials (BOM) \& Pinout Specification

## 1\. Complete Bill of Materials (Prototype Build)

|Subsystem|Qty|Component / Part Number|Key Electrical \& Pneumatic Specs|Notes|
|-|:-:|-|-|-|
|**Pressure Sensors**|2|**Honeywell 26PCCFA6G** (or **NXP MPX2050GP**)|Unamplified Wheatstone bridge, gauge, $10\\text{ mV/V}$ ($42.54\\text{ }\\mu\\text{V/mmHg}$ @ $3.3\\text{ V}$)|Use identical lot/model for Left (`Ch0`) and Right (`Ch1`)|
|**Simultaneous ADC**|1|**TI ADS131M02** (or **Mikroe ADC 15 Click**)|2-ch simultaneous 24-bit $\\Delta\\Sigma$, $\\text{PGA}=32$, $V\_{\\text{FS}}=\\pm 37.5\\text{ mV}$, $2\\text{ kSPS}$|Requires external $8.192\\text{ MHz}$ `CLKIN`|
|**Host MCU Bridge**|1|**PJRC Teensy 4.0** (ARM Cortex-M7)|$3.3\\text{ V}$ logic, hardware SPI Mode 1, $480\\text{ Mbps}$ USB CDC|Pins are **not** $5\\text{ V}$ tolerant|
|**Excitation LDO**|1|**TI LP5907-3.3** (or MCP1700-3302E)|Ultra-low-noise $3.3\\text{ V}$ LDO, $250\\text{ mA}$|Dedicated quiet $V\_{\\text{EXC}}$ for both sensor bridges|
|**AFE Anti-Alias RC**|4 / 2|$100\\text{ }\\Omega$ ($0.1%$) resistors + $100\\text{ nF}$ C0G caps|Differential $f\_c = 7.96\\text{ kHz}$ per channel|Mount within $10\\text{ mm}$ of `AINxP`/`AINxN`|
|**Air Pump**|1|**KOGE KPM12E** (or KPM14A)|$3.0\\text{ V DC}$, $\\le 460\\text{ mA}$, $0.9\\text{ L/min}$, max $\\ge 350\\text{ mmHg}$|Drive via low-side N-MOSFET + 1N5819 flyback diode|
|**Safety Dump Valve**|1|**KOGE KSV05A** (or CJV10-A03A1)|$3.0\\text{ V DC}$, **Normally Open (N.O.)**, $75\\text{ mA}$|Closes when energized; vents $< 3\\text{ s}$ on trip/power loss|
|**Linear Bleed Valve**|1|**3V Micro Proportional / PWM Bleed Valve**|Target linear deflation rate: $2.0\\text{–}3.0\\text{ mmHg/s}$|Or precision needle orifice + PWM dump pulsing|
|**Safety Comparator**|1|**TI TLV3701** + trimpot voltage divider|Latched hardware trip at $V\_{\\text{bridge}} \\ge 12.55\\text{ mV}$ ($\\approx 295\\text{ mmHg}$)|Hardware-cuts pump \& dump FET gates (IEC 80601-2-30)|
|**Cuffs \& Tubing**|2 / 1|Standard Adult Brachial Cuffs + $3\\text{ mm}$ ID Silicone Tubing|Two matched $1.0\\text{ m}$ cuff branches + $3\\text{ mm}$ barbed cross manifold|Keep left and right tube lengths identical ($\\pm 2\\text{ mm}$)|

\---

## 2\. Exact Electrical Pinout \& Wiring Table

### A. Wheatstone Bridge Sensors $\\rightarrow$ ADS131M02 (`PGA = 32`)

*Note: Honeywell 26PC pinout: Pin 1 = $+V\_{\\text{EXC}}$, Pin 2 = $+V\_{\\text{OUT}}$, Pin 3 = $\\text{GND}$, Pin 4 = $-V\_{\\text{OUT}}$.*

|Signal / Function|Sensor Pin|AFE Filter Component|ADS131M02 Pin (TSSOP-20)|Notes|
|-|-|-|-|-|
|**Bridge Excitation**|Left \& Right Pin 1|$10\\text{ }\\mu\\text{F} + 100\\text{ nF}$ bypass to `AGND`|`AVDD` (Pin 1)|Tie both bridges to the same quiet $3.3\\text{ V}$ rail|
|**Bridge Ground**|Left \& Right Pin 3|Star-point analog ground|`AGND` (Pin 2)|Keep separate from pump/valve motor ground return|
|**Left Cuff (`+OUT`)**|Left Sensor Pin 2|Series $100\\text{ }\\Omega$ ($0.1%$)|`AIN0P` (Pin 3)|Place $100\\text{ nF}$ C0G cap across `AIN0P`–`AIN0N`|
|**Left Cuff (`-OUT`)**|Left Sensor Pin 4|Series $100\\text{ }\\Omega$ ($0.1%$)|`AIN0N` (Pin 4)|Differential span: $0\\text{ to }+12.76\\text{ mV}$ ($0\\text{–}300\\text{ mmHg}$)|
|**Right Cuff (`+OUT`)**|Right Sensor Pin 2|Series $100\\text{ }\\Omega$ ($0.1%$)|`AIN1P` (Pin 6)|Place $100\\text{ nF}$ C0G cap across `AIN1P`–`AIN1N`|
|**Right Cuff (`-OUT`)**|Right Sensor Pin 4|Series $100\\text{ }\\Omega$ ($0.1%$)|`AIN1N` (Pin 5)|Differential span: $0\\text{ to }+12.76\\text{ mV}$ ($0\\text{–}300\\text{ mmHg}$)|

### B. ADS131M02 $\\rightarrow$ Teensy 4.0 (SPI Mode 1 + Master Clock)

|Signal|ADS131M02 Pin|Teensy 4.0 Pin|Direction|Electrical / Timing Requirement|
|-|-|-|-|-|
|**`DVDD` / `DGND`**|Pin 18 / Pin 17|`3.3V` / `GND`|Power|Bypass `DVDD` with $1\\text{ }\\mu\\text{F}$ ceramic cap|
|**`CLKIN` ($8.192\\text{ MHz}$)**|Pin 13|**Pin 9** (FlexPWM)|MCU $\\rightarrow$ ADC|$50%$ duty cycle square wave (`analogWriteFrequency(9, 8192000)`)|
|**`nCS` (Chip Select)**|Pin 11|**Pin 10** (`CS0`)|MCU $\\rightarrow$ ADC|Active-low; framed per 4-word ($96$-bit) SPI transaction|
|**`SCLK` (SPI Clock)**|Pin 12|**Pin 13** (`SCK0`)|MCU $\\rightarrow$ ADC|Configure `SPI\_MODE1` (`CPOL=0`, `CPHA=1`), $8\\text{ MHz}$|
|**`DIN` (MOSI)**|Pin 14|**Pin 11** (`MOSI0`)|MCU $\\rightarrow$ ADC|Sends `WREG` setup commands and `0x0000` (`NULL`) reads|
|**`DOUT` (MISO)**|Pin 15|**Pin 12** (`MISO0`)|ADC $\\rightarrow$ MCU|Shifts out `STATUS`, `CH0`, `CH1`, and `CRC`|
|**`nDRDY` (Data Ready)**|Pin 16|**Pin 2** (IRQ)|ADC $\\rightarrow$ MCU|Falling-edge interrupt every $500\\text{ }\\mu\\text{s}$ ($2\\text{ kSPS}$)|
|**`nSYNC / nRESET`**|Pin 10|**Pin 3** (GPIO)|MCU $\\rightarrow$ ADC|Hold HIGH during normal operation; pulse LOW $\\ge 2\\text{ ms}$ to reset|

### C. Pneumatic Actuators \& IEC 80601-2-30 Hardware Safety Interlock

|Actuator|Teensy 4.0 Control Pin|Driver Stage|Hardware Safety Override|
|-|-|-|-|
|**Air Pump (`KPM12E`)**|**Pin 4** (PWM)|IRLML6344 N-MOSFET + 1N5819 diode|Gate AND-gated with `TLV3701` comparator (`< 295 mmHg`)|
|**N.O. Safety Dump Valve (`KSV05A`)**|**Pin 5** (Digital)|IRLML6344 N-MOSFET + 1N5819 diode|Comparator trip pulls gate LOW $\\rightarrow$ valve opens immediately|
|**Slow-Bleed Valve**|**Pin 6** (PWM)|IRLML6344 N-MOSFET + 1N5819 diode|Closed-loop PID bleed targeting $2.5\\text{ mmHg/s}$ deflation|

\---

## 3\. Pneumatic Manifold Topology

```text
                  \[ KPM12E Pump ]
                         |
                 \[ 4-Way Cross Manifold ] ---- \[ KSV05A N.O. Safety Dump ]
                    /               \\          \[ Slow-Bleed Valve ]
        (1.0 m, 3mm ID)           (1.0 m, 3mm ID)
              |                         |
      \[ Tee -> Left Sensor ]    \[ Tee -> Right Sensor ]
              |                         |
      \[ Left Brachial Cuff ]    \[ Right Brachial Cuff ]

