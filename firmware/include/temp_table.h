#ifndef TEMP_TABLE_H
#define TEMP_TABLE_H

#include <stdint.h>

#define TEMP_TABLE_U16_LEN 672
#define TEMP_TABLE_F_LEN   4096

extern const uint16_t temp_table_u16[TEMP_TABLE_U16_LEN];
extern const float temp_table_f[TEMP_TABLE_F_LEN];

#endif
