#!/usr/bin/env python3
"""Put alioth's FocalTech touch driver into the star tree in place of star's own.

Star's bsd/dev/star/annibale_goodix.c is wired to the Xiaomi 11 Ultra and the POCO X5 Pro (wrap 1
clocks, pins 48-51, TLMM at 0x0f100000). The alioth 16.5 port (github.com/xiongnemo/hakios-alioth,
devices/redmi-k40/overlays/xnu/files/bsd/dev/hakios.goodix.c) is the same driver adapted to this
phone and reported working on it: serial engine 4 of wrap 0, the qup4 pins of the device tree,
reset gpio33 / irq gpio39, ldoc10 + ldoc1 through RPMh (looked up in the command DB by name). Its
interface to the rest of the kernel matches star's one for one (sys/annibale_input.h has the same
event codes and the same 0..65535 coordinates), so the port is a renaming:

  hakios_touch_post / HAKIOS_TOUCH_*   -> annibale_touch_post / ANNIBALE_TOUCH_*
  hakios_tl                            -> annibale_tl
  hakios.focaltech_fw.h                -> annibale_focaltech_fw.h (the same bytes under another guard)
  hakios_screen_off, hakios_touch_dark_idle  defined here: star has no display-off signal, so the
                                       driver polls as if the screen were on
  hakios_goodix_init                   -> alioth_fts_init, started 12 s late as star's own is (an
                                       early start contends with launchd's preboot on RPMh)

annibale_input.c then calls alioth_fts_init() where it called annibale_goodix_init(), so star's
driver never runs on this phone. Both still need boot-arg touchscreen=1.

usage: alioth_star_touch.py STAR_TREE ALIOTH_16_5_CHECKOUT
"""
import sys
from pathlib import Path

tree, ref = Path(sys.argv[1]), Path(sys.argv[2])
src = (ref / "devices/redmi-k40/overlays/xnu/files/bsd/dev/hakios.goodix.c").read_text()


def sub(text, old, new, count=None):
    n = text.count(old)
    if n == 0 or (count is not None and n != count):
        sys.exit("anchor %r found %d times" % (old, n))
    return text.replace(old, new)


src = sub(src, "#include <sys/hakios.input.h>", "#include <sys/annibale_input.h>", 1)
src = sub(src, '#include "hakios.focaltech_fw.h"', '#include "annibale_focaltech_fw.h"', 1)
src = sub(src, "extern void hakios_tl(", "extern void annibale_tl(", 1)
src = sub(src, "hakios_tl(", "annibale_tl(")
src = sub(src, "hakios_touch_post(", "annibale_touch_post(")
src = sub(src, "HAKIOS_TOUCH_", "ANNIBALE_TOUCH_")
src = sub(src, "extern volatile bool hakios_screen_off;",
          "static volatile bool hakios_screen_off;     /* (star: no display-off signal; always on) */", 1)
src = sub(src, "extern volatile uint32_t hakios_touch_dark_idle;",
          "static volatile uint32_t hakios_touch_dark_idle;", 1)
src = sub(src, "void\nhakios_goodix_init(void)\n{", "static void\nalioth_fts_start(void)\n{", 1)
if "hakios_" in src.replace("hakios_screen_off", "").replace("hakios_touch_dark_idle", "") \
        .replace("hakios_screen_power", ""):
    left = sorted({w for w in src.replace("(", " ").split() if w.startswith("hakios_")})
    sys.exit("names left from the 16.5 kernel: %s" % left)
src = src.rstrip("\n") + """

/* ---- star tree entry -------------------------------------------------------------------------- */

void alioth_fts_init(void);

static bool alioth_fts_inited;          /* annibale_input.c calls in twice (open and boot) */

static void
alioth_fts_delayed(void *parameter, wait_result_t result)
{
	(void)parameter; (void)result;
	delay_for_interval(12, NSEC_PER_SEC);
	alioth_fts_start();
}

void
alioth_fts_init(void)
{
	uint32_t enabled = 0;
	thread_t thread;

	if (alioth_fts_inited) {
		return;
	}
	if (!PE_parse_boot_argn("touchscreen", &enabled, sizeof(enabled)) || !enabled) {
		return;
	}
	alioth_fts_inited = true;
	if (kernel_thread_start(alioth_fts_delayed, NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
	}
}
"""
header = ("/*\n * Alioth (Redmi K40 / POCO F3) FocalTech touch screen, from the alioth iOS 16.5 port's\n"
          " * hakios.goodix.c, renamed for the star tree by tools/alioth_star_touch.py.\n */\n")
(tree / "bsd/dev/star/alioth_fts.c").write_text(header + src)

inp = tree / "bsd/dev/star/annibale_input.c"
text = inp.read_text()
if "alioth_fts_init" not in text:
    text = sub(text, "extern void annibale_goodix_init(void);",
               "extern void annibale_goodix_init(void);\nextern void alioth_fts_init(void);   /* alioth: in place of star's */", 1)
    text = sub(text, "\tannibale_goodix_init();", "\talioth_fts_init();", 2)
    inp.write_text(text)

files = tree / "bsd/conf/files"
text = files.read_text()
if "alioth_fts.c" not in text:
    text = sub(text, "bsd/dev/star/annibale_goodix.c\tstandard\n",
               "bsd/dev/star/annibale_goodix.c\tstandard\nbsd/dev/star/alioth_fts.c\tstandard\n", 1)
    files.write_text(text)
print("alioth_fts.c in", tree)
