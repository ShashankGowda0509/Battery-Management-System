# Modular BMS Engine: Design and Scaling Report

## Architecture
| Layer | File | Job |
|---|---|---|
| Configuration | bms_config.h | Cell count, window, limits |
| Analysis (portable C) | bms_engine.h / .c | All calculations, no hardware calls, no malloc |
| Hardware and consumers | sketch.ino | Reads inputs, logs, drives alarm |

Consumers use `bms_report()` and never recompute, so analysis logic exists in one place.

## Algorithms
- Weakest/strongest: one pass over the cell array. Imbalance = max - min.
- Trend: least-squares slope over the last 32 samples (16 s at 500 ms). Within +/-10 mV/min is "stable"; needs 8 samples.
- Threshold: 30 mV in mid SoC, 50 mV below 20% or above 85%, plus 20 mV per 1C of discharge.
- Levels: WARN above threshold, CRITICAL above 2x, clears below 80% of the trip point. Implausible voltage gives FAULT and resets the trend.

## Data structures
| Structure | Type | Size |
|---|---|---|
| Cell voltages | uint16_t[N], mV | 2N bytes |
| Imbalance history | uint16_t[32] ring buffer | 64 bytes, independent of N |
| Report | struct | grows with N |

Only the imbalance is stored over time. Storing every cell's history would need 64N bytes (1 KB at 16 cells).

## Scaling from 4 to 16 cells
| Item | 4 cells | 16 cells |
|---|---|---|
| sizeof(bms_report_t) | 48 B | 72 B |
| sizeof(bms_t) | 116 B | 140 B |
| Caller's input array | 8 B | 32 B |
| Cell scan iterations, O(N) | 4 | 16 |
| Regression iterations, O(H) | 32 | 32 |

Sizes were measured with a host gcc build. Total work is O(N + H). The float regression is expected to cost more than the scan, so update time should rise only slightly with N. Confirm with the "update us" value printed on the target.

On real hardware the acquisition path grows more than the analysis: 16 cells need a monitor IC (for example TI BQ76952) in place of direct ADC pins. Serial logging also grows with N.

## Limitations
- SoC is an input, not estimated.
- Thresholds are illustrative and need tuning for the actual cell chemistry.
- The trend assumes evenly spaced samples.
- A load change can look like a trend until it leaves the window.
- In simulation, cells 5 to 16 are derived from four potentiometers.
