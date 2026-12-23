/*
 * Measurement, protection, ALC and fan control, with the same behaviour as
 * the stock firmware (see ../docs/hardware-map.md).
 * Runs in the ADC DMA interrupt after every scan (~3.5 kHz).
 */
#ifndef MEAS_H
#define MEAS_H

#include <stdbool.h>
#include <stdint.h>

/* fault bits (same coding as stock), latched until PTT is released */
#define FAULT_HIGH_REVERSE  0x01u
#define FAULT_HIGH_SWR      0x02u
#define FAULT_OVER_CURRENT  0x08u
#define FAULT_LOW_EFF       0x10u
#define FAULT_ALC_LOST      0x20u
#define FAULT_OVER_DRIVE    0x40u
#define FAULT_CONTROL_STALL 0x100u     /* not in stock: control loop stopped */

#define DAC_ALC_IDLE        2730u      /* ~4.0 V on ACC pin 4 = no reduction */

typedef struct {
    float swr_in;       /* M0 */
    float swr_out;      /* M1 */
    float pin_rev;      /* M2  W */
    float pin_fwd;      /* M3  W */
    float pout_rev;     /* M4  W */
    float pout_fwd;     /* M5  W */
    float volt_mv;      /* M6  mV */
    float curr_a;       /* M7  A */
    float alc_ctl;      /* M8  DAC counts from the ALC loop */
    float eff;          /* M9  */
    float temp_c;       /* M10 degC */
    float atu_metric;   /* M11 reflection metric (ATU_G while TUNE=1) */
    float term_od;      /* M12 */
    float term_t;       /* M14 */
    float term_i;       /* M15 */
    float alc_out;      /* M17 DAC value written */
    float alc_integ;    /* M18 */
} meas_t;

void meas_init(void);
void meas_pass(const uint16_t *raw);     /* ADC callback */

/* inputs from the control loop */
void meas_set_pa_on(bool on);             /* stock g_2000008D (PA ON setting) */
void meas_set_tuning(bool on);            /* stock g_2000008C */

/* The control loop calls this on every pass (also while a tune blocks). If the
 * calls stop for MEAS_STALL_PASSES, the interrupt takes the PA out of line, as
 * PTT release and the CAT timeout are handled by that loop. Supervision starts
 * with the first call. Counted in passes, so it does not depend on SysTick. */
#define MEAS_STALL_PASSES 1766u           /* ~0.5 s at 283 us per pass */
void meas_control_alive(void);

/* outputs */
extern volatile meas_t meas;
uint32_t meas_faults(void);
float meas_pin_now(void);                 /* forward input power, W, no peak hold or blanking */
float meas_filtered(int rank);
uint32_t meas_passes(void);

/* fan tachometer on PC9 (FAN_SPEED1), updated about once per second */
#define FAN_TACH_PPR 2u                   /* pulses per revolution, usual for PC fans */
uint32_t meas_fan_tach_x10(void);         /* tacho pulses per second x10 */
uint32_t meas_fan_rpm(void);

#endif
