# Alioth FocalTech transport

`alioth_touch.c` validates the Alioth FTS report format and publishes normalized
contact samples through a callback. `alioth_geni_spi.c` implements a bounded,
polling QUPv3 GENI FIFO transaction with mode-0, CS0, full duplex, an integer
clock divider, and the FocalTech 150 µs CS-high guard. It accepts platform MMIO
callbacks so the register engine can be tested without touching the phone.
`alioth_cmd_db.c` validates a runtime CMD DB and resolves a named VRM resource
only when its record is unique, in-bounds, and has a VRM address type. It does
not map the CMD DB or issue RPMh writes by itself.
`alioth_dt_reg.c` decodes a selected big-endian device-tree `reg` tuple with
explicit address/size cell counts and rejects truncated, empty, or overflowing
regions; board glue must still locate and validate the relevant DT nodes.

Call `alioth_se4_clock_enable()` before `alioth_geni_spi_init()`, and pass its
`source_hz` and `clock_select` through. That clock code votes wrap0 M_AHB,
S_AHB, core, core 2x, and SE4, then either selects a decoded DFS perf level or
parks the non-DFS root on the 19.2 MHz CXO entry. It does not rewrite a
DFS-enabled RCG. `alioth_tlmm_apply()` may then program the six touch pins, but
only to a DT state returned by `alioth_tlmm_touch_config()`. GPIO 8/9/10 stay
unnamed: their electrical settings match, so TLMM cannot show which is MISO,
MOSI, or clock.

The intended connection is:

```c
alioth_touch_open(&touch, alioth_geni_spi_exchange, &geni,
    alioth_touch_redwood_post, 0);
```

This is not yet a complete XNU driver. The board layer still has to map the GCC
and TLMM windows from the live DT, call the clock and pin helpers above, vote
the two RPMh supplies, reset and identify the controller, start a polling
thread, and stop it safely on return to the loader. The XNU `bsd/conf/files`
and boot-init integration are also not present. Do not enable this code at boot
yet.

The integration must map the SE4 register window from the live device tree
(`0x990000`, size `0x4000`), set the SE4 source clock, and pass that source rate
and clock-select value to `alioth_geni_spi_init()`. The transfer ceiling is
10 MHz; the core selects a divider that cannot exceed it. GPIO 11 is CS0.

The live DT does not label the individual bus signals. The older Alioth-only
K40 overlay maps GPIO 8 to MISO, GPIO 9 to MOSI, and GPIO 10 to clock; it is
useful board-specific corroboration, not a fresh signal capture for this port.

The `apps_rsc` device-tree node has three register windows beginning at
`0x18200000`, `0x18210000`, and `0x18220000` (`drv-0` through `drv-2`). RPMh
code must map the selected application-processor `drv-2` window rather than
mistaking the node's first address for the active TCS window.

The FTS node references PM8150A L10 for `vdd-supply` and PM8150A L1 for
`vcc_i2c-supply`. In this device tree, L1 is fixed at 1.8 V; L10 has a 3.0 V
initial value and a 3.0–3.3 V range. These facts do not authorize hardcoding
RPMh resource addresses or programming them without a safe RPMh implementation.

The captured current device tree places `apps_rsc` `drv-2` at `0x18220000`
(`reg` entry 3, size `0x10000`, TCS offset `0xd00`) and the `qcom,cmd-db`
reserved-memory region at `0x80860000` (size `0x20000`). The regulator resources
are named `ldoc1` and `ldoc10`. Read these locations and names from the runtime
device tree, validate all lengths and CMD DB bounds, then check the resolved
addresses are VRM resources before sending RPMh writes.

Host-side clock and pin coverage (does not access device memory) is in
`tests/alioth_se4_clock_test.c` and `tests/alioth_tlmm_test.c`. Build them with
`gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_se4_clock_test.c kernel/bsd/dev/alioth/alioth_se4_clock.c -o /tmp/alioth_se4_clock_test && /tmp/alioth_se4_clock_test`
and
`gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_tlmm_test.c kernel/bsd/dev/alioth/alioth_tlmm.c -o /tmp/alioth_tlmm_test && /tmp/alioth_tlmm_test`.
Host-side parser coverage (does not access device memory) is in
`tests/alioth_cmd_db_test.c`; build it with
`gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_cmd_db_test.c kernel/bsd/dev/alioth/alioth_cmd_db.c -o /tmp/alioth_cmd_db_test && /tmp/alioth_cmd_db_test`.
The DT tuple decoder has the same kind of host-only coverage in
`tests/alioth_dt_reg_test.c`; build it with
`gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_dt_reg_test.c kernel/bsd/dev/alioth/alioth_dt_reg.c -o /tmp/alioth_dt_reg_test && /tmp/alioth_dt_reg_test`.
