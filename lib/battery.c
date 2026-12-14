/* cg: the battery (BAT2).

   OS 02.20 (and 02.00) keeps its battery level in one function,
   UpdateBatteryState (02.20 0x8029CC2C, 02.00 0x80238F68; the status bar's
   BatteryIcon, Battery Settings' screen and the OS's low-battery checks all
   call it). It reads the battery voltage from the ADC (0xA4610088: two
   readings, >>6, averaged; 0x8029381A), compares it with the thresholds of
   the battery type set in System > Battery Settings, and returns the state
   the icon shows:

       3, 2, 1   full, half, low (the icon's three bars),
       17        low batteries (the empty icon with a red outline),
       18        dead (the OS's key loop turns the calculator off).

   The OS keeps the last state (RAM byte, 02.20 0x8C0788C2): between 1 and 3
   it only goes down, and 17 or 18, once read, stays until the OS sets it back
   to 3 at power-off (PowerOff) and at start. Thresholds (raw ADC value v),
   the same in 02.20 and 02.00:

       Ni-MH                  3: v > 465   2: v > 447   1: v > 429   17: v > 402   else 18
       Alkaline (or not set)  3: v > 475   2: v > 429   1: v > 383   17: v > 347   else 18

   CG100+ calls that same function, in one world switch as the file calls
   and the power-off are (files.c, power.c), only when its bytes (with the
   ADC reader's and the battery type's) are exactly the stock OS's. The
   battery type is the OS's RAM byte (02.20 0x8C0B11BA), read and written as
   the OS's own getter and setter do (the setter also keeps a copy at
   0xFD8017C8): 0 not set, 1 Alkaline batteries, 2 Ni-MH. */
#include "battery.h"
#include <string.h>

typedef struct {
    char version[11];
    int api;                /* gint_cg100_get_CASIOWIN_API() on that OS */
    uint32_t update;        /* UpdateBatteryState */
    uint32_t type;          /* the battery type byte (RAM) */
    uint32_t copy;          /* the setter's copy of it (RAM) */
    struct { uint32_t a, n; } part[5];
    uint32_t fnv;           /* FNV-1a 32 of the parts, in order, in the stock image */
} os_battery_t;

/* parts: UpdateBatteryState with the setter and the getter after it (to the
   next function); the ADC reader with its helpers (to the next function);
   the getter's and setter's literal pool words (the type byte, the copy's
   setter); the copy's setter; its literal (0xFD8017C8) */
static os_battery_t const known[] = {
    { "02.20.0000", 3, 0x8029CC2Cu, 0x8C0B11BAu, 0xFD8017C8u,
      { { 0x8029CC2Cu, 0x114 }, { 0x802937EEu, 0x17A }, { 0x8029CEF4u, 8 },
        { 0x80293F9Au, 8 }, { 0x80293FDCu, 4 } }, 0xB21A1FE2u },
    { "02.00.0000", 2, 0x80238F68u, 0x8C0AFCDAu, 0xFD8017C8u,
      { { 0x80238F68u, 0x114 }, { 0x8022FB72u, 0x17A }, { 0x80239230u, 8 },
        { 0x802302DEu, 8 }, { 0x80230320u, 4 } }, 0x82515D40u },
};

static os_battery_t const *find(char const *version, int api, uint8_t const *rom)
{
    if(!version || !rom) return NULL;
    for(unsigned i = 0; i < sizeof known / sizeof *known; i++) {
        os_battery_t const *k = &known[i];
        if(memcmp(version, k->version, 10) || api != k->api) continue;
        uint32_t h = 0x811C9DC5u;
        for(int j = 0; j < 5; j++) {
            uint8_t const *p = rom + (k->part[j].a - 0x80000000u);
            for(uint32_t n = k->part[j].n; n--; ) h = (h ^ *p++) * 0x01000193u;
        }
        return h == k->fnv ? k : NULL;
    }
    return NULL;
}

uint32_t cg_battery_addr(char const *version, int api, uint8_t const *rom)
{
    os_battery_t const *k = find(version, api, rom);
    return k ? k->update : 0;
}

uint32_t cg_battery_type_addr(char const *version, int api, uint8_t const *rom)
{
    os_battery_t const *k = find(version, api, rom);
    return k ? k->type : 0;
}

#ifndef CG_BATTERY_HOST
#include "cg.h"
#include "tlb/tlb.h"
#include <gint/gint.h>
#include <gint/usb.h>

int gint_cg100_get_CASIOWIN_API(void);

/* checked once: the OS does not change while CG100+ runs */
static os_battery_t const *os(void)
{
    static int done;
    static os_battery_t const *k;
    if(!done) {
        k = find(cg_os_version(), gint_cg100_get_CASIOWIN_API(), (uint8_t const *)0x80000000);
        done = 1;
    }
    return k;
}

bool cg_battery_known(void)
{
    return os() != NULL;
}

int cg_battery_level(void)
{
    os_battery_t const *k = os();
    if(!k) return 0;
    /* RIG1: the rig owns the calculator; an OS call with the cable link open
       freezes it (files.c): keep the last reading instead */
    if(cg_files_sandbox || usb_is_open()) return 0;
    cg_clock_os();          /* CLK1: the OS's exact clock for its own code */
    int s = gint_world_switch(GINT_CALL((void *)k->update));
    gtlb_repair();
    s &= 0xFF;
    return (s >= 1 && s <= 3) || s == 17 || s == 18 ? s : 0;
}

int cg_battery_type(void)
{
    os_battery_t const *k = os();
    if(!k) return -1;
    int t = *(volatile uint8_t const *)k->type;
    return t <= 2 ? t : 0;
}

bool cg_battery_set_type(int type)
{
    os_battery_t const *k = os();
    if(!k || cg_files_sandbox) return false;
    uint8_t t = (type == 1 || type == 2) ? (uint8_t)type : 0;
    *(volatile uint8_t *)k->type = t;       /* as the OS's setter: the byte, */
    *(volatile uint8_t *)k->copy = t;       /* then its copy */
    return true;
}
#endif
