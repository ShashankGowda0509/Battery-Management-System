# Modular Battery Management System Engine

A small, portable C module that analyses a series string of battery cells: it finds the weakest and strongest cells, measures voltage imbalance, tracks whether the imbalance is growing, and raises alerts using limits that adapt to State of Charge (SoC) and discharge rate. An ESP32 sketch demonstrates it in the Wokwi simulator.

> This is a monitoring and analysis demo. It does not balance cells, disconnect the pack or provide hardware protection, so do not use it as the safety system of a real battery.

## Contents
- [Features](#features)
- [Project structure](#project-structure)
- [Architecture](#architecture)
- [How it works](#how-it-works)
- [API](#api)
- [Configuration](#configuration)
- [Running in Wokwi](#running-in-wokwi)
- [Scaling from 4 to 16 cells](#scaling-from-4-to-16-cells)
- [Limitations and future work](#limitations-and-future-work)

## Features
- Cell count set by one compile-time constant
- Weakest and strongest cell identification
- Imbalance trend using a least-squares slope
- Thresholds that adapt to SoC and discharge rate, with hysteresis
- Single report structure that any other task can reuse
- No dynamic memory and no hardware calls in the engine

## Project structure
| Path | Purpose |
|---|---|
| `BMS/BMS.ino` | ESP32 input reading, serial log, LED alarm |
| `BMS/bms_config.h` | Cell count, timing and limits |
| `BMS/bms_engine.h` | Public types and functions |
| `BMS/bms_engine.c` | Analysis logic |
| `WOKWI/diagram.json` | Wokwi circuit |
| `WOKWI/Execution_Image.png` | Screenshot of a simulation run |
| `Images/` | Circuit schematic and board concept |
| `report.md` | Short design report |

## Architecture
```mermaid
flowchart LR
    A[Cell voltages, SoC, current] --> B[bms_update]
    B --> C[(bms_report_t)]
    C --> D[Serial logger]
    C --> E[LED alarm]
    C --> F[Future tasks]
```
The engine receives numbers and returns a report. Replacing potentiometers with a battery monitor IC changes only the input code in `BMS.ino`.

## How it works
Each call to `bms_update()` runs these steps.

```mermaid
flowchart TD
    A[Copy cell voltages] --> B[Scan: min, max, average, imbalance]
    B --> C[Compute adaptive threshold]
    C --> D{All cells 2500 to 4250 mV?}
    D -- No --> E[FAULT, clear trend history]
    D -- Yes --> F[Store imbalance in ring buffer]
    F --> G[Fit slope and set trend]
    G --> H[Classify alert level]
```

### 1. Cell scan
One pass finds the lowest (weakest) and highest (strongest) voltage. Imbalance is their difference. On a tie, the lower cell index wins. "Weakest" means lowest voltage at that moment, not necessarily lowest capacity.

### 2. Adaptive threshold
`limit = base + 20 mV x C-rate`

| Condition | Base |
|---|---|
| SoC from 20% to 85% | 30 mV |
| SoC below 20% or above 85% | 50 mV |

The voltage curve is steeper near empty and full, so the same charge mismatch appears as more millivolts. The C-rate term allows for unequal voltage drop across cells under load. Charging current adds no allowance.

Example: at 50% SoC and 1C discharge, the limit is 30 + 20 = 50 mV.

These values are illustrative and need tuning against real cell data.

### 3. Trend
The last 32 imbalance values (about 16 s at 500 ms per sample) are fitted with a straight line. Its slope is reported in mV per minute.

| Slope | Trend |
|---|---|
| Fewer than 8 samples | UNKNOWN |
| Above +10 mV/min | RISING |
| Below -10 mV/min | FALLING |
| Otherwise | STABLE |

A fitted line is much less sensitive to one noisy reading than the difference between two samples.

### 4. Alert levels
| Level | Enters when | LED |
|---|---|---|
| OK | Imbalance within the limit | Off |
| WARN | Above the limit | Blinking |
| CRITICAL | Above twice the limit | On |
| FAULT | A cell reads outside 2500 to 4250 mV | On |

WARN and CRITICAL clear only after the imbalance falls to 80% of the trip point or lower. This stops the alarm from flickering.

## API
| Function | Description |
|---|---|
| `bms_init(&bms)` | Reset all state |
| `bms_update(&bms, cell_mv, soc_pct, current_ma)` | Process one sample. Positive current means discharge |
| `bms_report(&bms)` | Read-only pointer to the latest results |
| `bms_trend_str()`, `bms_level_str()` | Text for logging |

```c
static bms_t bms;
uint16_t cells[BMS_NUM_CELLS];

bms_init(&bms);
/* every BMS_SAMPLE_MS: fill cells[], then */
bms_update(&bms, cells, soc_pct, current_ma);

const bms_report_t *r = bms_report(&bms);
if (r->level >= LEVEL_WARN) {
    /* r->weakest is zero-based */
}
```

The report holds cell voltages, pack and average voltage, min, max, imbalance, threshold, weakest and strongest index, SoC, C-rate, slope, trend, level and sample count.

The module is not thread-safe. If another RTOS task reads the report, protect it with a mutex or pass it a copy.

## Configuration
Edit `bms_config.h`.

| Constant | Default | Meaning |
|---|---|---|
| `BMS_NUM_CELLS` | 4 | Cells in series |
| `BMS_HISTORY_LEN` | 32 | Trend window, in samples (255 maximum) |
| `BMS_MIN_TREND_PTS` | 8 | Samples needed before reporting a trend |
| `BMS_SAMPLE_MS` | 500 | Sample period |
| `BMS_CAPACITY_MAH` | 2500 | Used to compute C-rate |
| `BMS_CELL_MIN_MV`, `BMS_CELL_MAX_MV` | 2500, 4250 | Valid cell range |
| `BMS_THR_MID_MV`, `BMS_THR_END_MV` | 30, 50 | Base thresholds |
| `BMS_SOC_LOW_PCT`, `BMS_SOC_HIGH_PCT` | 20, 85 | Where the end thresholds apply |
| `BMS_THR_PER_C_MV` | 20 | Extra limit per 1C |
| `BMS_TREND_BAND` | 10 | Stable band, mV/min |

## Running in Wokwi
1. Create a new ESP32 Arduino project on [wokwi.com](https://wokwi.com).
2. Replace the contents of Wokwi's `sketch.ino` with those of `BMS/BMS.ino`.
3. Replace `diagram.json` with `WOKWI/diagram.json`.
4. Add `bms_config.h`, `bms_engine.h` and `bms_engine.c` from `BMS/` as new files.
5. Start the simulation and open the Serial Monitor.

![Circuit schematic](Images/bms_wokwi_circuit_schematic.png)

| Component | ESP32 pin | Range |
|---|---|---|
| Cell 1 to 4 potentiometers | GPIO 34, 35, 32, 33 | 3000 to 4200 mV |
| SoC potentiometer | VP (GPIO 36) | 0 to 100% |
| Current potentiometer | VN (GPIO 39) | 0 to 7500 mA |
| Alarm LED with 220 ohm resistor | GPIO 2 | |

Things to try:
1. Lower cell 3 slowly and watch OK change to WARN, then CRITICAL.
2. Raise the current and watch the limit increase.
3. Set SoC below 20% and watch the base limit become 50 mV.
4. Restore cell 3 and watch the trend fall.

The FAULT state cannot be triggered from the potentiometers, because their range stays inside the valid cell voltages.

For the Arduino IDE, open `BMS/BMS.ino`. The other source files in the same folder are included automatically.

### Example run
At 60% SoC and no load, an imbalance of 44 mV against a 30 mV limit raised WARN.

![Wokwi simulation run](WOKWI/Execution_Image.png)

## Scaling from 4 to 16 cells
Set `BMS_NUM_CELLS` to 16. No engine code changes.

| Item | 4 cells | 16 cells |
|---|---|---|
| `sizeof(bms_report_t)` | 48 B | 72 B |
| `sizeof(bms_t)` | 116 B | 140 B |
| Input array | 8 B | 32 B |
| Cell scan iterations | 4 | 16 |
| Trend fit iterations | 32 | 32 |

- **Memory:** grows by 2 bytes per cell in each voltage array. History stores only imbalance, so it stays at 64 bytes.
- **Execution time:** O(N + H), where N is the cell count and H the window length. The sketch prints the measured update time; record it on your target.
- **Data structures:** fixed arrays and a ring buffer, sized at compile time.

Sizes were measured with a host GCC build. In Wokwi, cells 5 to 16 are synthesized from the four potentiometers. Real 16-cell hardware needs a monitor IC such as the TI BQ76952.

## Board concept
An illustration of possible hardware. It has not been built or tested.

![Board concept](Images/bms_manufactured_board_concept.png)

## Limitations and future work
| Limitation | Possible improvement |
|---|---|
| SoC is an input | Coulomb counting with voltage correction |
| Thresholds are not from cell data | Characterise the chosen cell |
| Load changes can look like a trend | Compare trends only at similar current |
| Assumes evenly spaced samples | Timestamp each sample |
| No balancing or protection | Add a monitor and protection IC |