#include "bms_engine.h"

static const uint8_t CELL_PIN[4] = { 34, 35, 32, 33 };
static const uint8_t SOC_PIN = 36, CURRENT_PIN = 39, LED_PIN = 2;

static bms_t bms;

static uint16_t adc_avg(uint8_t pin)
{
    uint32_t s = 0;
    for (int i = 0; i < 8; i++) s += analogRead(pin);
    return s / 8;
}

/* Hardware layer: replace this with BQ76952 / LTC6811 reads on real hardware.
 * Cells 5..16 are SIMULATED from the four pots plus a small fixed offset. */
static void read_cells(uint16_t mv[BMS_NUM_CELLS])
{
    uint16_t pot[4];
    for (int i = 0; i < 4; i++)
        pot[i] = map(adc_avg(CELL_PIN[i]), 0, 4095, 3000, 4200);
    for (int i = 0; i < BMS_NUM_CELLS; i++)
        mv[i] = pot[i % 4] + (i / 4) * 2;
}

/* Consumer 1: logging */
static void log_task(const bms_report_t *r, uint32_t us)
{
    Serial.printf("\n#%lu  SoC %u%%  %.2fC  pack %lu mV  (update %lu us)\n",
                  (unsigned long)r->sample_count, r->soc_pct, r->c_rate,
                  (unsigned long)r->pack_mv, (unsigned long)us);
    for (int i = 0; i < BMS_NUM_CELLS; i++)
        Serial.printf("C%d=%u%s", i + 1, r->cell_mv[i], (i % 4 == 3) ? "\n" : "  ");
    if (BMS_NUM_CELLS % 4) Serial.println();
    Serial.printf("weak C%u (%u)  strong C%u (%u)  avg %u\n",
                  r->weakest + 1, r->min_mv, r->strongest + 1, r->max_mv, r->avg_mv);
    Serial.printf("imbalance %u / limit %u mV  trend %s (%+.1f mV/min)  [%s]\n",
                  r->imbalance_mv, r->threshold_mv, bms_trend_str(r->trend),
                  r->slope_mv_per_min, bms_level_str(r->level));
}

/* Consumer 2: alarm. Same report, no duplicated analysis. */
static void alarm_task(const bms_report_t *r)
{
    bool on = false;
    if (r->level == LEVEL_WARN) on = (millis() / 500) % 2;
    if (r->level >= LEVEL_CRITICAL) on = true;
    digitalWrite(LED_PIN, on);
}

void setup()
{
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
    bms_init(&bms);
}

void loop()
{
    static uint32_t next = 0;
    if ((int32_t)(millis() - next) >= 0) {
        next += BMS_SAMPLE_MS;
        uint16_t mv[BMS_NUM_CELLS];
        read_cells(mv);
        uint8_t soc = map(adc_avg(SOC_PIN), 0, 4095, 0, 100);
        int32_t ma  = map(adc_avg(CURRENT_PIN), 0, 4095, 0, 3 * BMS_CAPACITY_MAH);

        uint32_t t0 = micros();
        bms_update(&bms, mv, soc, ma);
        uint32_t dt = micros() - t0;

        log_task(bms_report(&bms), dt);
    }
    alarm_task(bms_report(&bms));
}
