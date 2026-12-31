#ifndef BMS_ENGINE_H
#define BMS_ENGINE_H

#include <stdint.h>
#include <stdbool.h>
#include "bms_config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { TREND_UNKNOWN, TREND_FALLING, TREND_STABLE, TREND_RISING } bms_trend_t;
typedef enum { LEVEL_OK, LEVEL_WARN, LEVEL_CRITICAL, LEVEL_FAULT } bms_level_t;

/* Everything a consumer needs. Consumers read this and never recompute. */
typedef struct {
    uint16_t cell_mv[BMS_NUM_CELLS];
    uint32_t pack_mv;
    uint16_t avg_mv, min_mv, max_mv, imbalance_mv, threshold_mv;
    uint8_t  weakest, strongest;     /* zero-based cell index */
    uint8_t  soc_pct;
    float    c_rate;                 /* discharge only */
    float    slope_mv_per_min;
    bms_trend_t trend;
    bms_level_t level;
    uint32_t sample_count;
} bms_report_t;

typedef struct {
    uint16_t history[BMS_HISTORY_LEN];  /* ring buffer of imbalance */
    uint8_t  head, count;
    bms_report_t report;
} bms_t;

void bms_init(bms_t *b);
/* Call every BMS_SAMPLE_MS. current_ma > 0 means discharging. */
void bms_update(bms_t *b, const uint16_t cell_mv[BMS_NUM_CELLS],
                uint8_t soc_pct, int32_t current_ma);
const bms_report_t *bms_report(const bms_t *b);
const char *bms_trend_str(bms_trend_t t);
const char *bms_level_str(bms_level_t l);

#ifdef __cplusplus
}
#endif
#endif
