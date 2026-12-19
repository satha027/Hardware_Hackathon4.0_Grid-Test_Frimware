/* Real row-major matrix ownership; peripheral masks are board facts, not drive code. */
#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
#include "app_config.h"
#include "matrix_map.h"
/** @brief One physical needle owner; expander 0 means GPIO, otherwise H1..H3. */
typedef struct { uint8_t channel, owner, expander, gpio, connector_pin; const char *label; } board_probe_t;
#define BOARD_LED_ACTIVE_LEVEL 1
#define BOARD_ROW(pin,owner,exp,value,connector,label) {pin,owner,exp,value,connector,label},
static const board_probe_t board_probes[] = { MATRIX_ROWS(BOARD_ROW) };
#undef BOARD_ROW
/* Unique case labels are compiler constraints: duplicates fail every build. */
#define BOARD_RESOURCE_CASE(pin,owner,exp,value,connector,label) case ((owner)*256+(exp)*32+(value)): break;
/** @brief Compile-time unique physical resource check; no hardware access. */
static inline void board_assert_unique(void)
{
    switch (-1) { MATRIX_ROWS(BOARD_RESOURCE_CASE) default: break; }
}
#undef BOARD_RESOURCE_CASE
#define BOARD_PIN_CASE(pin,owner,exp,value,connector,label) case pin: break;
/** @brief Compile-time unique global channel check. */
static inline void board_assert_channels(void)
{
    switch (-1) { MATRIX_ROWS(BOARD_PIN_CASE) default: break; }
}
#undef BOARD_PIN_CASE
#define BOARD_RESERVED_1 UINT32_C(0x0034c00f)
#define BOARD_RESERVED_2 UINT32_C(0x00080030)
#define BOARD_RESERVED_3 UINT32_C(0x0000000f)
#define BOARD_CHECK(pin,owner,exp,value,connector,label) \
 _Static_assert((pin)>=1 && (pin)<=64, "channel range"); \
 _Static_assert((exp)==0 || ((owner)==2 && (exp)<=3 && (value)!=3 && (value)<8), "PCF mapping"); \
 _Static_assert((exp)!=0 || ((value)<24 && ((BOARD_RESERVED_##owner & (UINT32_C(1)<<(value)))==0)), "peripheral overlap");
MATRIX_ROWS(BOARD_CHECK)
#undef BOARD_CHECK
#define BOARD_U1(pin,owner,exp,value,connector,label) + ((owner)==1 && (exp)==0)
#define BOARD_U2(pin,owner,exp,value,connector,label) + ((owner)==2 && (exp)==0)
#define BOARD_U3(pin,owner,exp,value,connector,label) + ((owner)==3 && (exp)==0)
#define BOARD_EXP(pin,owner,exp,value,connector,label) + ((exp)!=0)
_Static_assert((0 MATRIX_ROWS(BOARD_U1))==11,"U1 count");
_Static_assert((0 MATRIX_ROWS(BOARD_U2))==16,"U2 count");
_Static_assert((0 MATRIX_ROWS(BOARD_U3))==16,"U3 count");
_Static_assert((0 MATRIX_ROWS(BOARD_EXP))==21,"expander count");
#undef BOARD_U1
#undef BOARD_U2
#undef BOARD_U3
#undef BOARD_EXP
_Static_assert(sizeof(board_probes)/sizeof(board_probes[0])==64, "complete matrix");
#endif
