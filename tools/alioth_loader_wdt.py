#!/usr/bin/env python3
"""Give the alioth-kit loader a watchdog that resets the phone when nobody can reach it.

The loader arms a watchdog only on redwood (the hypervisor's virtual one, by SMC). On alioth
nothing was armed, so a run whose USB died left the phone in a dead fastboot until someone held
the power button (runs 9 and 10, 2026-12-26). This patch arms the APSS hardware watchdog that
the phone's own device tree describes (qcom,msm-watchdog, reg 0x17c10000, the block Linux's
msm_watchdog drives) and feeds it only while the host has sent a USB command within
WDT_HOST_SILENCE_S seconds. If the link wedges, the loader hangs, or the host simply stops
talking, the bite comes 30 s later and the phone restarts into Android.

Registers as in Linux drivers/soc/qcom/watchdog_v2.c: RST 0x04 (write 1 to pet), EN 0x08 (bit 0
enable, bit 1 bark interrupt -- left masked: nothing here takes the interrupt), STS 0x0c,
BARK_TIME 0x10, BITE_TIME 0x14, counting a 32765 Hz sleep clock.

usage: alioth_loader_wdt.py LOADER_C   (rewrites the file in place; refuses a second application)
"""
import sys

path = sys.argv[1]
src = open(path, encoding="utf-8").read()
if "WDT_APSS_PHYS" in src:
    sys.exit("already patched")


def sub(old, new, count=1):
    global src
    n = src.count(old)
    if n != count:
        sys.exit("anchor found %d times, expected %d:\n%s" % (n, count, old))
    src = src.replace(old, new)


sub("static void wdt_pet(void);\nstatic int wdt_armed;\n",
    "static void wdt_pet(void);\nstatic int wdt_armed;\nstatic int wdt_apss;        /* alioth's APSS watchdog (below) */\n")

sub("#define WDT_BITE_MS        30000u\n",
    "#define WDT_BITE_MS        30000u\n"
    "\n"
    "/* alioth: the APSS watchdog of the phone's device tree (qcom,msm-watchdog), fed only while the\n"
    " * host talks, so a wedged run restarts the phone into Android without anyone at it */\n"
    "#define WDT_APSS_PHYS      0x17c10000UL\n"
    "#define WDT_APSS_RST       0x04\n"
    "#define WDT_APSS_EN        0x08\n"
    "#define WDT_APSS_STS       0x0c\n"
    "#define WDT_APSS_BARK      0x10\n"
    "#define WDT_APSS_BITE      0x14\n"
    "#define WDT_APSS_HZ        32765u\n"
    "#define WDT_APSS_MAX_MS    31000u         /* the bite counter is 20 bits of the sleep clock */\n"
    "#define WDT_HOST_SILENCE_S 90             /* no USB command for this long: stop feeding it */\n"
    "static int wdt_apss;\n"
    "\n"
    "static inline void\n"
    "wdt_apss_w(uint32_t off, uint32_t v)\n"
    "{\n"
    "\t*(volatile uint32_t *)(uintptr_t)(WDT_APSS_PHYS + off) = v;\n"
    "}\n"
    "\n"
    "static inline uint32_t\n"
    "wdt_apss_r(uint32_t off)\n"
    "{\n"
    "\treturn *(volatile uint32_t *)(uintptr_t)(WDT_APSS_PHYS + off);\n"
    "}\n")

sub("static void\n"
    "wdt_pet(void)\n"
    "{\n"
    "\tif (wdt_armed) {\n"
    "\t\tsmc_call(VIRT_WDT_PET, 0, 0, NULL, NULL);\n"
    "\t}\n"
    "}\n",
    "static void\n"
    "wdt_pet(void)\n"
    "{\n"
    "\tif (!wdt_armed) {\n"
    "\t\treturn;\n"
    "\t}\n"
    "\tif (wdt_apss) {\n"
    "\t\tif (seconds_since(usb_last_command_at) < WDT_HOST_SILENCE_S) {\n"
    "\t\t\twdt_apss_w(WDT_APSS_RST, 1);\n"
    "\t\t}\n"
    "\t\treturn;\n"
    "\t}\n"
    "\tsmc_call(VIRT_WDT_PET, 0, 0, NULL, NULL);\n"
    "}\n")

sub("\tif (ms > 65000) {\n"
    "\t\tms = 65000;\n"
    "\t}\n"
    "\tif (wdt_armed) {\n",
    "\tif (ms > 65000) {\n"
    "\t\tms = 65000;\n"
    "\t}\n"
    "\tif (wdt_armed && wdt_apss) {\n"
    "\t\tuint32_t ticks = (uint32_t)((ms > WDT_APSS_MAX_MS ? WDT_APSS_MAX_MS : ms) * WDT_APSS_HZ / 1000);\n"
    "\n"
    "\t\twdt_apss_w(WDT_APSS_BARK, ticks);\n"
    "\t\twdt_apss_w(WDT_APSS_BITE, ticks);\n"
    "\t\twdt_pet();\n"
    "\t\treturn;\n"
    "\t}\n"
    "\tif (wdt_armed) {\n")

sub("\tif (PLAT != &platform_redwood) {\n"
    "\t\treturn; /* SMC is not routed anywhere useful on QEMU virt */\n"
    "\t}\n",
    "#if defined(LOADER_ALIOTH)\n"
    "\tif (PLAT == &platform_alioth) {\n"
    "\t\tuint32_t ticks = WDT_BITE_MS * WDT_APSS_HZ / 1000;\n"
    "\n"
    "\t\tusb_last_command_at = READ_SYSREG(CNTVCT_EL0);   /* the host that booted us counts as talking */\n"
    "\t\twdt_apss_w(WDT_APSS_EN, 0);\n"
    "\t\twdt_apss_w(WDT_APSS_BARK, ticks);\n"
    "\t\twdt_apss_w(WDT_APSS_BITE, ticks);\n"
    "\t\twdt_apss_w(WDT_APSS_RST, 1);\n"
    "\t\twdt_apss_w(WDT_APSS_EN, 1);                    /* bite only: the bark interrupt stays masked */\n"
    "\t\twdt_apss = 1;\n"
    "\t\twdt_armed = 1;\n"
    "\t\tprint(\"watchdog: APSS at %x armed, bite %d ms, fed while the host talks (%d s); en=%x bite=%x\\n\",\n"
    "\t\t    (uint64_t)WDT_APSS_PHYS, (uint64_t)WDT_BITE_MS, (uint64_t)WDT_HOST_SILENCE_S,\n"
    "\t\t    (uint64_t)wdt_apss_r(WDT_APSS_EN), (uint64_t)wdt_apss_r(WDT_APSS_BITE));\n"
    "\t\treturn;\n"
    "\t}\n"
    "#endif\n"
    "\tif (PLAT != &platform_redwood) {\n"
    "\t\treturn; /* SMC is not routed anywhere useful on QEMU virt */\n"
    "\t}\n")

# the run loops fed it only for the kernel's announced budget; with the APSS watchdog the host's
# silence decides instead (inside wdt_pet), so a healthy run under a watching host goes on
sub("\t\tif (wdt_armed && seconds_since(last_pet) >= 5 && seconds_since(started) < budget + 60) {\n",
    "\t\tif (wdt_armed && seconds_since(last_pet) >= 5 && (wdt_apss || seconds_since(started) < budget + 60)) {\n")
sub("\t\tif (wdt_armed && seconds_since(last_pet) >= 5 && seconds_since(run_started) < run_budget + 60) {\n",
    "\t\tif (wdt_armed && seconds_since(last_pet) >= 5 && (wdt_apss || seconds_since(run_started) < run_budget + 60)) {\n")

open(path, "w", encoding="utf-8").write(src)
print("patched", path)
