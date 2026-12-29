#ifndef TTF_PORTUGUESE_H
#define TTF_PORTUGUESE_H
#include "../../src/european/european.h"

/* The Portuguese numerals of both varieties. They differ in the scale (bilhão, mil milhões), in zero hora
   and in words, which are rows: pt-PT has only the rows that are not the Brazilian ones. */
#define PT_BR "pt-BR"
#define PT_PT "pt-PT"

ttf_status_t pt_cardinal(const ttf_engine_t *e, ttf_buffer_t *b, const char *tag, const char *digits, size_t n,
                         char agreement);
ttf_status_t pt_ordinal(const ttf_engine_t *e, ttf_buffer_t *b, unsigned value, char agreement);
ttf_status_t pt_fraction(const ttf_engine_t *e, ttf_buffer_t *b, const char *tag, unsigned over, unsigned under,
                         char agreement, int use);
ttf_status_t pt_clock(const ttf_engine_t *e, ttf_buffer_t *b, const char *tag, unsigned hour, unsigned minute, int second,
                      char style);
/* What the rows of either variety must hold; a missing one is an error of the resources. */
ttf_status_t pt_complete(const ttf_engine_t *e, const char *tag, ttf_resource_diagnostic_t *d);
#endif
