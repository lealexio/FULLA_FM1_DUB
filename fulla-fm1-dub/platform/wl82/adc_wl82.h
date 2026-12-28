#ifndef FULLA_ADC_WL82_H
#define FULLA_ADC_WL82_H

#include <stdint.h>

void     fulla_adc_init(void);
void     fulla_adc_poll(void);
float    fulla_adc_get_master(void);     /* 0.0 .. 1.0 smoothed */
uint16_t fulla_adc_get_master_raw(void); /* 0 .. 1023 */

#endif /* FULLA_ADC_WL82_H */
