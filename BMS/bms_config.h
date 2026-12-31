#ifndef BMS_CONFIG_H
#define BMS_CONFIG_H

#ifndef BMS_NUM_CELLS
#define BMS_NUM_CELLS        4      /* the only line to change: 4 .. 16 */
#endif

#define BMS_HISTORY_LEN      32     /* trend window, in samples */
#define BMS_MIN_TREND_PTS    8
#define BMS_SAMPLE_MS        500
#define BMS_CAPACITY_MAH     2500

#define BMS_CELL_MIN_MV      2500   /* outside this range = sensor/cell fault */
#define BMS_CELL_MAX_MV      4250

/* Illustrative limits for NMC. Tune with real cell data. */
#define BMS_THR_MID_MV       30     /* flat part of the OCV curve */
#define BMS_THR_END_MV       50     /* steep ends: same mismatch, more mV */
#define BMS_SOC_LOW_PCT      20
#define BMS_SOC_HIGH_PCT     85
#define BMS_THR_PER_C_MV     20     /* extra allowance per 1C (IR spread) */
#define BMS_TREND_BAND       10.0f  /* mV/min treated as "stable" */

#endif
