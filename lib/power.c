/* cg: power off (PWR1).

   SHIFT+AC on the OS: GetKey (02.20 0x8022D2CE) calls the OS's PowerOff with
   r4 = 1; Auto Power Off (the key loop, 0x8029C5EE) and HOME (0x803A4A12) call
   the same function the same way. gint's table has 0 for PowerOff on the
   fx-CG100 (gint_poweroff() jumps to 0 and crashes); these are the addresses,
   found and checked as in cgos/tests/pwr1test.py and REPORT-pwr1.md.

   PowerOff(1): the OS saves its VRAM, shows its off message for about a second
   over it, turns the panel and the backlight off, then sleeps (SDRAM in
   self-refresh) between RTC ticks until ON; then the panel, the backlight at
   the OS's level, and a return to the caller. It is called here exactly as the
   file calls are (files.c): one gint_world_switch(), the remote link closed
   around it, gtlb_repair() after. */
#include "power.h"
#include <string.h>

typedef struct {
    char version[11];
    int api;            /* gint_cg100_get_CASIOWIN_API() on that OS */
    uint32_t addr;      /* PowerOff */
    uint32_t len;       /* its bytes: up to the next function, literal pools included */
    uint32_t fnv;       /* FNV-1a 32 of those bytes in the stock image */
} os_power_t;

static os_power_t const known[] = {
    { "02.20.0000", 3, 0x80306F50u, 0x4D0, 0x4DA0310Du },
    { "02.00.0000", 2, 0x802A2428u, 0x4AC, 0xE49F7510u },
};

static uint32_t fnv1a(uint8_t const *p, uint32_t n)
{
    uint32_t h = 0x811C9DC5u;
    while(n--) h = (h ^ *p++) * 0x01000193u;
    return h;
}

uint32_t cg_power_off_addr(char const *version, int api, uint8_t const *rom)
{
    if(!version || !rom) return 0;
    for(unsigned i = 0; i < sizeof known / sizeof *known; i++) {
        os_power_t const *k = &known[i];
        if(memcmp(version, k->version, 10) || api != k->api) continue;
        if(fnv1a(rom + (k->addr - 0x80000000u), k->len) != k->fnv) return 0;
        return k->addr;
    }
    return 0;
}

#ifndef CG_POWER_HOST
#include "cg.h"
#include "tlb/tlb.h"
#include <gint/gint.h>
#include <gint/usb.h>

int gint_cg100_get_CASIOWIN_API(void);

/* the OS's own screen buffer, 384 x 216 (OS 02.00 and 02.20; remote.c) */
#define OS_VRAM ((uint16_t *)0xAC000000)

bool cg_power_off(void)
{
    return cg_power_off_with(1);
}

void (*cg_power_wake)(void);

/* OS 02.20's backlight levels (lib/backlight.c): applied now, and the user's */
#define OS_LEVEL_APPLIED ((volatile uint8_t *)0x8C0B11B8)
#define OS_LEVEL_USER    ((volatile uint8_t *)0x8C0B11B9)

/* BAT2: r4 = 0 is the OS's own dead-battery off (its key loop, 0x8029CC1C):
   the same off without the off message */
bool cg_power_off_with(int message)
{
    if(cg_files_sandbox) return false;   /* the rig must still be able to press ON */
    uint32_t a = cg_power_off_addr(cg_os_version(), gint_cg100_get_CASIOWIN_API(),
        (uint8_t const *)0x80000000);
    if(!a) return false;

    /* The OS's off message goes over the OS's screen, and ON shows that screen
       again until the add-in redraws: make it this add-in's (the middle
       384 x 216 of the panel), as the OS has it over one of its own apps. */
    uint16_t const *src = gint_vram + DWIDTH * ((DHEIGHT - 216) / 2) + (DWIDTH - 384) / 2;
    for(int y = 0; y < 216; y++)
        memcpy(OS_VRAM + 384 * y, src + DWIDTH * y, 384 * 2);

    /* BOOT2: PowerOff(0) begins with "user level = applied level" (02.20
       0x80306FFC..0x80307006; the off message path does not). The applied
       byte is whatever was last set (0 or 1 after a dim, lib/backlight.c's
       own levels), so the Backlight Level setting could come back changed:
       make the two agree first, so the copy changes nothing. */
    if(!message && !memcmp(cg_os_version(), "02.20.0000", 10)) {
        uint8_t u = *OS_LEVEL_USER;
        if(u >= 1 && u <= 5) *OS_LEVEL_APPLIED = u;
    }

    cg_clock_os();          /* CLK1: the OS's exact clock before its power-off */
    bool usb = usb_is_open();
    if(usb) cg_remote_stop();
    gint_world_switch(GINT_CALL((void *)a, message ? 1 : 0));
    gtlb_repair();
    if(cg_power_wake) cg_power_wake();  /* BOOT2: before anything else */
    if(usb) cg_remote_start();
    return true;
}
#endif
