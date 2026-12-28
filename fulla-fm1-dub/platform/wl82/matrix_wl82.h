#ifndef FULLA_MATRIX_WL82_H
#define FULLA_MATRIX_WL82_H

#include <stdint.h>

/* Starts TIMER5 (10 kHz, IRQ 63, Core 0 priority 5) direct-register matrix scanner */
void fulla_matrix_init(void);

/* Consumes pending debounced notes, buttons, and quadrature encoder detents (call from main task) */
void fulla_matrix_dispatch(void);

#endif /* FULLA_MATRIX_WL82_H */
