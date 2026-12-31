#include <string.h>
#include "bms_engine.h"

_Static_assert(BMS_NUM_CELLS >= 2 && BMS_NUM_CELLS <= 255, "cell count");
_Static_assert(BMS_HISTORY_LEN <= 255, "history index is uint8_t");

void bms_init(bms_t *b) { memset(b, 0, sizeof *b); }

const bms_report_t *bms_report(const bms_t *b) { return &b->report; }

/* One pass over the cells: O(N). Returns false if any cell is implausible. */
static bool scan_cells(bms_report_t *r)
{
    bool valid = true;
    uint32_t sum = 0;
    r->weakest = r->strongest = 0;

    for (uint8_t i = 0; i < BMS_NUM_CELLS; i++) {
        uint16_t v = r->cell_mv[i];
        sum += v;
        if (v < r->cell_mv[r->weakest])   r->weakest = i;
        if (v > r->cell_mv[r->strongest]) r->strongest = i;
        if (v < BMS_CELL_MIN_MV || v > BMS_CELL_MAX_MV) valid = false;
    }
    r->pack_mv = sum;
    r->avg_mv  = (uint16_t)(sum / BMS_NUM_CELLS);
    r->min_mv  = r->cell_mv[r->weakest];
    r->max_mv  = r->cell_mv[r->strongest];
    r->imbalance_mv = r->max_mv - r->min_mv;
    return valid;
}

static void history_push(bms_t *b, uint16_t v)
{
    b->history[b->head] = v;
    b->head = (uint8_t)((b->head + 1) % BMS_HISTORY_LEN);
    if (b->count < BMS_HISTORY_LEN) b->count++;
}

/* Least-squares slope over the window, oldest sample first: O(H). */
static float history_slope(const bms_t *b)
{
    int n = b->count;
    int oldest = (b->head + BMS_HISTORY_LEN - n) % BMS_HISTORY_LEN;
    float sx = 0, sy = 0, sxx = 0, sxy = 0;

    for (int x = 0; x < n; x++) {
        float y = b->history[(oldest + x) % BMS_HISTORY_LEN];
        sx += x; sy += y; sxx += (float)x * x; sxy += x * y;
    }
    float den = n * sxx - sx * sx;
    if (den == 0.0f) return 0.0f;
    float per_sample = (n * sxy - sx * sy) / den;
    return per_sample * (60000.0f / BMS_SAMPLE_MS);
}

static uint16_t adaptive_threshold(uint8_t soc, float c_rate)
{
    bool at_end = soc < BMS_SOC_LOW_PCT || soc > BMS_SOC_HIGH_PCT;
    float thr = at_end ? BMS_THR_END_MV : BMS_THR_MID_MV;
    return (uint16_t)(thr + BMS_THR_PER_C_MV * c_rate);
}

/* Hysteresis: a level clears only below 80% of its trip point. */
static bms_level_t classify(uint16_t imb, uint16_t thr, bms_level_t prev)
{
    uint32_t crit = 2u * thr;
    if (imb > crit) return LEVEL_CRITICAL;
    if (prev == LEVEL_CRITICAL && imb * 10u > crit * 8u) return LEVEL_CRITICAL;
    if (imb > thr) return LEVEL_WARN;
    if ((prev == LEVEL_WARN || prev == LEVEL_CRITICAL) && imb * 10u > thr * 8u)
        return LEVEL_WARN;
    return LEVEL_OK;
}

void bms_update(bms_t *b, const uint16_t cell_mv[BMS_NUM_CELLS],
                uint8_t soc_pct, int32_t current_ma)
{
    bms_report_t *r = &b->report;
    memcpy(r->cell_mv, cell_mv, sizeof r->cell_mv);
    r->soc_pct = soc_pct > 100 ? 100 : soc_pct;
    r->c_rate  = current_ma > 0 ? (float)current_ma / BMS_CAPACITY_MAH : 0.0f;
    r->sample_count++;

    bool valid = scan_cells(r);
    r->threshold_mv = adaptive_threshold(r->soc_pct, r->c_rate);

    if (!valid) {                 /* don't let bad data pollute the trend */
        b->head = b->count = 0;
        r->slope_mv_per_min = 0.0f;
        r->trend = TREND_UNKNOWN;
        r->level = LEVEL_FAULT;
        return;
    }

    history_push(b, r->imbalance_mv);
    r->slope_mv_per_min = history_slope(b);

    if (b->count < BMS_MIN_TREND_PTS)             r->trend = TREND_UNKNOWN;
    else if (r->slope_mv_per_min >  BMS_TREND_BAND) r->trend = TREND_RISING;
    else if (r->slope_mv_per_min < -BMS_TREND_BAND) r->trend = TREND_FALLING;
    else                                            r->trend = TREND_STABLE;

    r->level = classify(r->imbalance_mv, r->threshold_mv, r->level);
}

const char *bms_trend_str(bms_trend_t t)
{
    static const char *const s[] = { "UNKNOWN", "FALLING", "STABLE", "RISING" };
    return s[t];
}

const char *bms_level_str(bms_level_t l)
{
    static const char *const s[] = { "OK", "WARN", "CRITICAL", "FAULT" };
    return s[l];
}
