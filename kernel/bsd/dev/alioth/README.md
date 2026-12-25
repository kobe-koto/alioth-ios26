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
MOSI, or clock. `alioth_fts_reset()` then pulses GPIO 33 the way `fts_reset_proc`
does: output low, 1 ms, output high, then `hold_ms` if it is non-zero.
`alioth_fts_irq_prepare()` sets GPIO 39 to input and programs the Kona
falling-edge detect encoding, but leaves the summary enable bit clear.
Falling-edge is the focaltech source overwriting the DT flags, not a live
polarity read. Oneshot is recorded as software policy; TLMM has no oneshot bit.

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

Host-side clock, pin, and reset/IRQ coverage (does not access device memory) is in
`tests/alioth_se4_clock_test.c`, `tests/alioth_tlmm_test.c`, and
`tests/alioth_fts_gpio_test.c`. Build them with
`gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_se4_clock_test.c kernel/bsd/dev/alioth/alioth_se4_clock.c -o /tmp/alioth_se4_clock_test && /tmp/alioth_se4_clock_test`
and
`gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_tlmm_test.c kernel/bsd/dev/alioth/alioth_tlmm.c -o /tmp/alioth_tlmm_test && /tmp/alioth_tlmm_test`
and
`gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_fts_gpio_test.c kernel/bsd/dev/alioth/alioth_fts_gpio.c -o /tmp/alioth_fts_gpio_test && /tmp/alioth_fts_gpio_test`.
Host-side parser coverage (does not access device memory) is in
`tests/alioth_cmd_db_test.c`; build it with
`gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_cmd_db_test.c kernel/bsd/dev/alioth/alioth_cmd_db.c -o /tmp/alioth_cmd_db_test && /tmp/alioth_cmd_db_test`.
The DT tuple decoder has the same kind of host-only coverage in
`tests/alioth_dt_reg_test.c`; build it with
`gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_dt_reg_test.c kernel/bsd/dev/alioth/alioth_dt_reg.c -o /tmp/alioth_dt_reg_test && /tmp/alioth_dt_reg_test`.

`alioth_dsu_volumes.h` maps a `system_gsi` image as two APFS containers. The OS
container is the NXSB at logical 0. The cryptex is the next NXSB within 64 MB
after that container, not a hardcoded file offset. Extents that are not 4K-aligned
are rejected. The header does not touch the phone. Host coverage is
`tests/alioth_dsu_volumes_test.c`:
`gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_dsu_volumes_test.c -o /tmp/alioth_dsu_volumes_test && /tmp/alioth_dsu_volumes_test`.
The loader that serves this is not in this repository.

`alioth_dsu_root.h` parses `dsu_vol=` and names the slices `ios_os` /
`ios_cryptex`. The kernel root is `ufs_ios_os`, not `ufs_darwin`: that lmi
name expected a GPT darwin partition, which this port must not create. When
the name `darwin` is free, the loader still publishes a read-only virtual
alias of `ios_os` as `darwin` so the applied tree's `redwood_ufs.c` can point
`disk1s1` at the OS container. That client is already in the k60pro-applied
xnu-12377 tree; it is not an xnu-8796 import. `alioth_identity.h` holds the
locked V57 / V57AP / iPhone18,3 / t8150 / chip-id 0x8150 / board-id 0x08
values and the 1125×2436 framebuffer rewrite. Neither header is in
`bsd/conf/files`. The overlay's PE_init_platform wrapper applies the identity
table; it is not a driver. Host coverage:
`gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_dsu_root_test.c -o /tmp/alioth_dsu_root_test && /tmp/alioth_dsu_root_test`
and
`gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_identity_test.c -o /tmp/alioth_identity_test && /tmp/alioth_identity_test`.
`tools/alioth_pe_identity.py` inserts that apply into a copy of `pexpert/arm/pe_init.c`. The header does not call `strstr`: XNU pexpert has no such function. It does not compile or boot a kernel.
The Alioth loader already writes those same identity fields into the DT it
hands the kernel. The pe_init apply is a second write of the locked values
so the linked image carries `V57AP` / `iPhone18,3` / `t8150`. `oem identity`
reports them from fastboot.

`alioth_platform.h` records that Alioth's GIC relative pair is the same
one the k60pro tree calls redwood. GIC alone must not enable those drivers.
Host coverage: `tests/alioth_platform_test.c`.
`tools/alioth_xnu_overlay.sh` copies these headers into an applied
xnu-12377 tree, patches `pe_init.c`, makes `platform_blocks_legacy_drivers`
return true on chip-id 0x8150 or `/arm-io alioth=1`, inserts
`loader_checkpoint` 48–80 and 84 around `machine_startup` /
`kernel_bootstrap` / `kernel_bootstrap_thread` / `bsd_init`, then 87–94
after `VFS_ROOT` / `set_rootvnode` / rootauth / `imageboot_needed` /
`devfs_kernel_mount` / `redwood_input_init` / `bsd_utaskbootstrap`.
It skips `redwood_audio_init` (annibale iris/SMMU/PCIe are not Kona).
It shortens the IOBSD wait for a
`ufs_` rootdev, calls `redwood_ufs_init` before `setconf`, and makes
`IOFindBSDRoot` return the redwood UFS bdev for `ufs_*` / `disk1s1`
instead of waiting for IOMedia. It does not compile. RAM `oem run` of the overlay kernel needs
`bootcpu=7` in the payload cmdline (`ufs=2 bootcpu=7`) so the loader
stays on core 0 and can answer UFS mailbox requests.
