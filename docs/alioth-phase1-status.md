# Alioth Phase 1 status

**Phase 1 has not passed.** SpringBoard now starts on the device, but the display remains black after the loader handoff; visible UI and real touch remain unverified.
Phase 0 remains the only passed gate; its device-specific evidence is in
[`alioth-phase0-probe.md`](alioth-phase0-probe.md).

## Checkpoint: 2026-12-24

This checkpoint records the current handoff state. It is not a Phase 1 pass:

- Host-side touch, GENI FIFO, CMD DB, FDT `reg`, SE4 GCC vote/root-clock, touch
  TLMM config, and FocalTech reset/IRQ sequencing tests pass under strict GCC
  and Clang ASan/UBSan builds; the XNU integration and hardware path remain
  incomplete.
- The selected 23G90 OS and SystemOS AEA members were fetched with ZIP CRC
  validation and decrypted successfully. Each file is one plaintext APFS
  container that fills the file: OS `0x245a00` × 4096 = 9,758,048,256 bytes,
  SystemOS `0x139a00` × 4096 = 5,261,754,368 bytes. On the disabled DSU the
  cryptex starts at logical byte 9,758,048,256. There is no padding between
  them. The tail after the cryptex is zeros.
- The Linux IIG stop is cleared for the pinned k60pro tree only. GitHub Actions
  run `51579795997` completed successfully and uploaded the un-overlaid
  `mach.development.bcm2837` toolchain proof (`IOExtensiblePaniclog`, no V57
  identity). It must not be booted. Run `51612238670`
  (https://github.com/kobe-koto/alioth-ios26/actions/runs/51612238670) then
  linked the Alioth overlay of the same tree: Mach-O arm64
  `mach.development.bcm2837`, 20,113,232 bytes, SHA-256
  `ad28c0e258632f58a8ca608ab8d6ebe52c7ac31435e83a5a6e5b8c78e1635a3e`, Darwin
  25.6.0 / `xnu-12377.121.6`, with `IOExtensiblePaniclog`, `V57AP`,
  `iPhone18,3`, `t8150`, and `redwood_ufs`. No `iPhone10,3` / `D22` / `t8015`.
  The k60pro build still uses `MACHINE=BCM2837`; this is not a flash target.
  Parser strings `gpu=` / `touchscreen=` / `adreno` remain in the image — do
  not pass those boot args. Host-packed run payload is `ufs=2` only (loader
  adds `debug=0x8 cpus=1 dsu_vol= rootdev=ufs_ios_os fbwidth=1125
  fbheight=2436`). GPT still matches the Phase 0 baseline.
- On the Phase 0 phone, GPIO 33 is the live `fts_reset_gpio` output and GPIO 39
  is the live edge-triggered `fts_ts` IRQ. Mux, drive, and bias were not read:
  this kernel has neither debugfs nor a `/dev/mem` driver. No register write or
  SPI transaction was issued.
- The existing DSU was replaced through `gsi_tool` and left disabled. No
  partition-table change or direct partition write was run. The only `fastboot`
  commands for Phase 1 were four RAM `boot`s of the loader, each followed by
  `reboot`. The GPT baseline matched before and after each.
- The Alioth loader now keeps both containers on the `system_gsi` extents instead
  of RAM-copying the first one. `oem dsu volumes` reports the two NXSB offsets
  and, when the name is free, `darwin alias ios_os, read only`. With `ufs=2` it
  publishes read-only virtual partitions `system_gsi`, `ios_os`, `ios_cryptex`,
  and that darwin alias (never a write target, not a GPT partition), adds
  `dsu_vol=` and `rootdev=ufs_ios_os` when the payload did not set them, and
  refuses a RAM copy of a two-container image. Host coverage is
  `tests/alioth_dsu_volumes_test.c` and `tests/alioth_dsu_root_test.c`. A fourth
  RAM boot's `oem identity` reported `V57 V57AP iPhone18,3 t8150` and
  `chip 8150 board 08`; volumes still reported the NXSB offsets and
  `darwin alias ios_os, read only`; probe was OKAY. The loader DT no longer
  presents iPhone10,3 / t8015 / chip-id 0x8015. It adds `fbwidth=1125 fbheight=2436`
  and `/arm-io alioth=1`. Further RAM `fastboot boot`s of that loader, then
  `fastboot stage` of the overlay kernel and `oem run N`, reached
  `loader_checkpoint` 1–5 (`start_first_cpu`) and 10–21 (`arm_init` through
  `PE_init_platform`, `arm_vm_init`, `serial_init`, kprintf/console, immediately
  before `machine_startup`). Each of those returned `checkpoint N 0` with the
  loader USB still up. `oem run 0` (no checkpoint) and
  `loader_return_after=8` both dropped USB; Android came back via bootloader
  reset. Run `51617522662` then returned through checkpoints 48–52
  (`machine_conf`, `kernel_bootstrap`, `printf(version)`, `vm_mem_bootstrap`).
  The loader log at 52 contains `Darwin Kernel Version 25.6.0` and VM
  bootstrap; it is a log banner, not SpringBoard. Checkpoints 53–59 also
  returned (`console_init` through immediately before `load_context`).
  60–65 returned (`kernel_bootstrap_thread` through `PE_init_iokit`).
  Checkpoint 66 after `bsd_init()` dropped USB. 67–70 returned
  (`throttle_init` through `process_name`); 71 (just before
  `vfs_mountroot`) dropped USB. 72–76 returned (`fdt_init`, MACF,
  `bsd_bufferinit`, `vfsinit`, `bsd_autoconf`). Checkpoint 77 after
  `setconf()` / `IOFindBSDRoot` dropped USB. Shortening the IOBSD wait
  for `ufs_` (run `51635349967`) did not help: checkpoint 77 still
  dropped USB in a few seconds. `redwood_ufs` publishes devfs nodes, not
  IOMedia named `ufs_ios_os`, and `redwood_ufs_init` ran after `setconf`.
  The overlay now inits UFS before `setconf` and short-circuits
  `IOFindBSDRoot` onto that bdev. Run `51641025270` linked it.
  RAM `oem run` returned 76, 77, and 71: the log shows
  `BSD root: ufs_ios_os via redwood_ufs` and 123 UFS partitions.
  Checkpoint 66 after `bsd_init()` still dropped USB. Run `51644645772`
  added 78–80: checkpoint 78 after `vfs_mountroot` also dropped USB, so
  the hang is inside `vfs_mountroot` / `apfs_mountroot`. Run `51647420561`
  returned 81 (`apfs_mount_common`) and 82 (first `ufs_strategy`); 83
  (first loader answer) dropped USB. The mailbox write may not be visible
  to core 0. Overlay now cleans the ask/answer lines and adds checkpoint
  85 on the first IOSleep in that wait. Run `51649271791` returned 85
  (timebase works; wait reaches IOSleep) and still dropped USB at 83.
  Mailbox is now mapped `VM_WIMG_DEFAULT` instead of `WCOMB`. With
  `bootcpu=7` (kernel on core 7, loader on core 0) checkpoint 83 and 78
  returned: APFS mounted `ufs_ios_os`. 79 (`IOSecureBSDRoot`) dropped USB;
  that call is now skipped. RAM `oem run 80` then returned; unconstrained
  66 after `VFS_ROOT` hit `GenericARMPE::haltRestart(7)` (`kPEPanicBegin`)
  on the rootauth panic. Overlay `7a7ef75` (run `51777650835`) continues
  on `FSIOC_KERNEL_ROOTAUTH` failure; two RAM `oem run 66`s of that
  image dropped USB with no log. Checkpoints 87–93 returned
  (`VFS_ROOT`, `set_rootvnode`, rootauth, `imageboot_needed`,
  `devfs`, `redwood_input_init`). 94 (before `bsd_utaskbootstrap`)
  dropped USB even with `-nobsdmgroot`. Overlay skips
  `redwood_audio_init` (annibale iris/SMMU/PCIe). 95–98 and 66 then
  returned; the 94 log shows `LuckG23G90.V57OS`, `alioth: rootauth 25,
  continuing`, and the Adreno/cpufreq guards. Unconstrained `oem run 0`
  after that still dropped USB. 99 and 100 returned;
  101 (`vm_page_init_local_q(machine_info.max_cpus)`) dropped USB.
  Overlay now calls `vm_page_init_local_q(1)` so the uni-processor
  path skips per-CPU queues. 103 (`thread_bind`) then returned;
  104 (`resume_cluster_powerdown`) dropped USB. That call waits for
  other cores that `cpus=1` never starts; the overlay now skips it.
  102 returned after skipping `vm_pages_array_finalize`. 105 returned
  with `bsd_utaskbootstrap` skipped. Unconstrained `oem run 0` still
  dropped USB in `vm_pageout` and again in a `delay()` park: once the
  boot thread yields, other threads kill USB. `splhigh` plus `wfi`
  park kept USB up: unconstrained `oem run 0` stayed `running` with
  heartbeat for 10+ s, log still ending at the Adreno guard. Restoring
  `bsd_utaskbootstrap` plus a 50/150/300ms `delay()` window still
  produced the same 24123-byte log and no `load_init_program`; 500ms
  dropped USB. `delay()` busy-waits when `get_preemption_level()!=0`,
  so those windows never scheduled initproc. Overlay now
  `enable_preemption` + `thread_block` for 3s (checkpoint 109 if AST
  never ran), and checkpoints 107/108 around `load_init_program` in
  `bsdinit_task`. RAM of that image returned 105 with the same Adreno
  log; continuing into `thread_block` dropped USB in ~3s with no
  `load_init_program`. Overlay now directed-handoffs the bootstrap
  thread to initproc (`thread_run_queue_remove_for_handoff` +
  `thread_run`) instead of an open block. RAM payload is
  `ufs=2 bootcpu=7`. DSU stayed disabled, slot `_a`, GPT unchanged.
  No flash. Not a Phase 1 pass.

## Kernel baseline

- The required upstream baseline is Apple XNU `xnu-12377.121.6`, peeled commit
  `ac9718fb1af618d5ce8678d0dc6e8a58f252216f`. The tag object and commit are distinct.
- At inspected `k60pro-ios26-adaptation` revision `c4ab3613050480c916f6fc2dbc209e3cfbccf934`,
  `apply.sh` produced `/tmp/xnu-12377.121.6` on branch `redwood26` (provenance
  `e9dfbf91977d53a5b21a9096f2aaac87dc70ed297bf2b82a071acb86180256a2`, 78 pieces).
  That tree already contains `bsd/dev/redwood_ufs.c`, which talks to this loader's
  `RDWBLOCK` v3 page and creates `/dev/ufs_NAME`. Alioth's GIC relative pair is
  the same as that tree's redwood detect (`0x17600000` / `0x17660000`), so
  `platform_blocks_legacy_drivers()` does **not** trip on this phone. GPU/Goodix
  still need boot args; do not pass `adreno=`, `gpu=`, or `touchscreen=`. Do not
  boot that kernel until an Alioth discriminator (`chip-id 0x8150` or
  `/arm-io alioth=1`) gates those paths. `tools/alioth_xnu_overlay.sh`
  inserts that guard and the V57 `pe_init` apply into an applied tree.
  `.github/workflows/build-alioth-xnu-12377.yml` runs on macos-15-intel.
  Run `51608462742` failed compiling `pe_init.c` on `strstr`. The header
  now scans with `memcmp`. Run `51612238670` linked the overlay kernel.
  Do not flash it. Do not boot the un-overlaid proof image. The k30pro
  `k30pro-ios26-core-fixes.patch` does not apply to this tree (missing
  `bsd/dev/star/*`; `kern_exec.c` and `sleh.c` contexts differ). Do not force it.
  Do not boot this tree's BCM2837 artifact or an unmodified socrates kernel.
- `kernel/bsd/dev/alioth/alioth_identity.h` holds the locked V57 identity and
  1125×2436 framebuffer rewrite; `alioth_dsu_root.h` parses `dsu_vol=` and names
  `ufs_ios_os`. Host tests pass. `tools/alioth_pe_identity.py` inserts the apply into
  a copy of `pe_init.c` without `strstr`. Neither header is
  in `bsd/conf/files`. The overlay kernel returned from `arm_init`
  checkpoint 21 on the phone; `kernel_bootstrap` has not.
  `alioth_touch.c` is still a standalone report parser, not an XNU SPI driver.

## Touch protocol evidence

The Alioth Android kernel is `4.19.325`; its boot log binds `fts_ts` to the SPI touchscreen
and reports device ID `0x5652`. The open Alioth `aosp-16` kernel source at
`KopsourcesORG/KosminorKernel-Alioth` commit `dc53fdef4ffe293f7643329941d88925add1e257`
corroborates the parser's wire-format assumptions:

- `focaltech_spi.c`: read command `0xa0`, three dummy bytes, status at RX byte 3,
  CRC-16/Kermit with little-endian CRC bytes, and 150 µs CS-high delay.
- `focaltech_core.c` / `focaltech_core.h`: ID registers `0xa3` and `0x9f` return
  `0x56` and `0x52`; touch data uses register `0x01`, a count at report byte 1,
  then ten six-byte contact records beginning at byte 2.
- The device tree gives coordinate maxima 8640 × 19200; the Linux driver configures
  inclusive maxima as `x_max - 1` and `y_max - 1`, matching 8639 × 19199 in the parser.

The host tests now assert the SPI header/dummy bytes and exercise status failures,
out-of-range coordinates, count mismatch, duplicate IDs, invalid event values, and an
explicit release report. This is source-level protocol validation, not a comparison
against a captured live SPI transaction. Both strict GCC and Clang ASan/UBSan runs pass:

```sh
gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_touch_test.c \
  kernel/bsd/dev/alioth/alioth_touch.c -o /tmp/alioth_touch_test && /tmp/alioth_touch_test
clang -std=c11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined \
  -fno-omit-frame-pointer tests/alioth_touch_test.c kernel/bsd/dev/alioth/alioth_touch.c \
  -o /tmp/alioth_touch_test_san && /tmp/alioth_touch_test_san
```

## SE4 transport groundwork

The exact Alioth Linux source at commit
`dc53fdef4ffe293f7643329941d88925add1e257` confirms the Kona clock binding values
in the live DT: SE4 clock ID `96`, wrapper M_AHB `132`, and S_AHB `133`. Its
`gcc-kona.c` maps the SE4 root command register to GCC offset `0x174d0`, the SE4
branch status to `0x174cc`, and the shared vote register to `0x52008`; the QUP
wrapper vote bits are 9, 8, 6, and 7, with SE4 at bit 14. The pinctrl source
assigns the `qup4` mux function to GPIOs 8–11. The live device tree selects
GPIOs 8–10 for the bus and GPIO 11 for CS. The MISO/MOSI/clock assignment within
8–10 is still not independently confirmed.

The same live DT fixes PM8150A L1 at 1.8 V and gives L10 a 3.0 V initial value
with a 3.0–3.3 V range. The new `alioth_geni_spi.c` is a bounded FIFO-only SE
transport and `alioth_touch_redwood.c` maps parser events to the XNU 12377
`redwood_touch_post()` producer. Neither file is in the XNU `bsd/conf/files`
list yet; no RPMh driver, board glue, kernel build, or hardware SPI transaction
has been validated.

The new FIFO code has a host mock test for a 71-byte transaction, partial final
word, divider selection and basic rejection paths. Strict GCC and Clang
ASan/UBSan runs pass. The parser, transport and Redwood ABI bridge also pass a
Clang syntax-only compile against the applied XNU 12377 overlay and local
iPhoneOS 16.5 SDK. This checks interfaces and C syntax only, not a linked XNU
kernel or hardware behavior.

`alioth_cmd_db.c` now has a host-side, read-only parser for CMD DB v3. It checks
the header, slave entry-table and value-data spans, duplicate names, and both
the slave and address resource types before returning a VRM address. Its mock
database tests cover success, missing/invalid names, wrong type, duplicate
records, and malformed bounds. It is not yet called by an XNU board driver and
does not issue RPMh requests.

`alioth_dt_reg.c` decodes big-endian FDT `reg` tuples using explicit cell
counts, with checks for truncated properties, unsupported cell counts, empty
regions, and address overflow. This is host-tested parsing groundwork only; it
does not locate the `apps_rsc` or `qcom,cmd-db` DT nodes in XNU. Both parsers
pass strict host tests, Clang ASan/UBSan, and ARM64/iPhoneOS 16.5 SDK syntax
checks.

```sh
gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_geni_spi_test.c \
  kernel/bsd/dev/alioth/alioth_geni_spi.c -o /tmp/alioth_geni_spi_test && \
  /tmp/alioth_geni_spi_test
clang -std=c11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined \
  -fno-omit-frame-pointer tests/alioth_geni_spi_test.c \
  kernel/bsd/dev/alioth/alioth_geni_spi.c -o /tmp/alioth_geni_spi_test_san && \
  /tmp/alioth_geni_spi_test_san
```

The Alioth-only legacy K40 overlay in `hakios-alioth` maps GPIO 8/9/10 to
MISO/MOSI/clock and reports touch as working on that board. This is useful
board-specific corroboration, but it is not a fresh SPI capture or evidence
that the new transport works. The live `apps_rsc` node lists three windows;
`0x18220000` is `drv-2`, not the node's first address at `0x18200000`.

The current phone's captured DT provides the data for dynamic runtime lookup:
`/soc/rsc@18200000` has `drv-2` at `0x18220000` with size `0x10000` and
`qcom,tcs-offset=<0xd00>`; `/reserved-memory/reserved-memory@80860000` is the
`qcom,cmd-db` region at `0x80860000` with size `0x20000`. The touch regulator
nodes name their RPMh resources `ldoc1` and `ldoc10`. These are verified facts
for this current DT, not constants to hardcode; the driver must read and bounds-
check the DT and command database before writing a TCS request.

## iOS 26.6.2 payload acquisition

The official iPhone18,3 IPSW is available at the Apple CDN URL recorded in the
handoff. Apple metadata reports build `23G90`, size `11,481,186,987` bytes, and
SHA-256 `df5557bbfb2461e77b85dc7bef660af40e431d27e9750087850852d6890e8a3a`.
The full IPSW has not been downloaded or verified. `tools/ipsw_members.py` uses
HTTP byte ranges and ZIP64 metadata to list members and fetch one member with
CRC32 validation. The `BuildManifest.plist` member was fetched and its ZIP CRC
passed.

The manifest's `v57ap` erase identity names `094-96558-090.dmg.aea` as `OS`
(8,388,608,000 bytes, stored in the ZIP), `094-95851-092.dmg.aea` as
`Cryptex1,SystemOS` (2,013,265,920 bytes, stored), and `094-96441-094.dmg` as
`Cryptex1,AppOS` (14,680,064 bytes, deflated). The SystemOS payload has been
fetched selectively to `/tmp/23G90-system-cryptex.aea`; its declared size and
ZIP CRC32 pass. Its SHA-256 is
`4b46576ee03e8b4353b443a1343f4851014172d978ae75128f5a1f2b654862d2`. The AEA
member was decrypted successfully with the public `ipsw` AEA implementation
and embedded FCS-key database (source commit
`98b1f447b99317c0e4ab12850dedbf4794bb78d2`). The resulting raw APFS image is
`/home/koto/.cache/alioth-phase1-23G90/system-cryptex/23G90-system-cryptex`,
5,261,754,368 bytes, SHA-256
`48f22bc4e265db11d42f5604f36e77cbac94b5ab372ecf9dceb88079a1aa346d`. AEA
authentication/decryption passed; this is still only the SystemOS Cryptex, not
the full system root volume. It has not been mounted or preflighted with the
loader. `7z` recognizes its output as an APFS container and lists its files,
but reports Apple ZBM/LZBITMAP streams as unsupported; extracting complete file
contents needs a compatible decoder.

The OS root AEA member was subsequently fetched to
`/home/koto/.cache/alioth-phase1-23G90/23G90-os-root.aea`, with the declared
8,388,608,000-byte size and ZIP CRC32 passing. Its SHA-256 is
`6f0a09d97dcb687987c4e16916270ec765ff1660fed9fe05fa6cb118da9c866c`.
Decryption produced
`/home/koto/.cache/alioth-phase1-23G90/os-root/23G90-os-root`, a
9,758,048,256-byte APFS image with SHA-256
`6fd8b6cfea6cdca8b3ef6e6e5847cd12f7a301207cd8c31b1877600d3dfcb2e7`.
Reading `SystemVersion.plist` from the decrypted image confirms version
`26.6.2` and build `23G90`. This validates the payload identity only; it does
not prove that the loader can read, mount, or boot the volume.

## SE4 clock and TLMM groundwork

Host-only. No GCC or TLMM register was written on the phone. `adb devices`
showed no attached device, so the live pin-state comparison was not run.

`alioth_se4_clock.c` votes the wrap0 clocks named by the live DT and by
`gcc-kona.c` at KosminorKernel-Alioth commit
`dc53fdef4ffe293f7643329941d88925add1e257`:

- APSS vote `0x52008`: M_AHB bit 6, S_AHB bit 7, core bit 8, core 2x bit 9, SE4
  bit 14. Other bits are preserved. A failed enable restores the previous vote.
- Halt registers are M_AHB `0x17004`, S_AHB `0x17008` (halt check skipped when
  its hwcg bit 1 is set), core `0x23000`, core 2x `0x23008`, and SE4 `0x174cc`.
- The SE4 root command register is `0x174d0`. If DFS is enabled at offset
  `0x14` bit 0, the RCG is not rewritten. A perf level is accepted only when its
  hid field is non-zero and its parent is TCXO (src 0, 19.2 MHz), GPLL0 main
  (src 1, 600 MHz), or GPLL0 even (src 6, 300 MHz). Those parent rates are the
  rates implied by `ftbl_gcc_qupv3_wrap0_s2_clk_src` in that file, not a PLL
  measurement. Any other parent fails closed. `clock_select` is that DFS index
  and is what `alioth_geni_spi_init()` writes to `GENI_CLK_SEL`.
- If DFS is off, the root is programmed to the CXO entry (pre_div 1, src 0,
  HW_CLK_CTRL set) and the update bit is polled. `source_hz` is 19200000 and
  `clock_select` is 0.
- Release clears only SE4 bit 14, then waits 10 µs. Shared wrapper votes stay
  set.

`alioth_tlmm.c` programs only the six touch pins, and only electrical values
present in the live DT states. Offsets are relative to the TLMM window at
`0xf000000`:

- Active GPIO 8/9/10: `qup4`, 6 mA, pull-down, ctl offsets `0x908000`,
  `0x909000`, `0x90a000`. The DT lists both `bias-disable` and
  `bias-pull-down`; Linux `pinconf-generic` applies pull-down last. GPIO 11:
  `qup4`, 16 mA, pull-up, `0x90b000`. GPIO 33 and 39: gpio function, 8 mA,
  pull-up, `0x521000` and `0x527000`.
- Sleep, and the reset/IRQ release state, are encoded from the same DT nodes.
  Apply rejects any other drive, bias, or mux.
- GPIO 8/9/10 have identical configuration. A TLMM readback cannot identify
  MISO, MOSI, or clock. The legacy K40 overlay's assignment remains unverified.

`alioth_fts_gpio.c` sequences only GPIO 33 and GPIO 39. It does not program
mux, drive, or bias; that remains `alioth_tlmm_apply()`. Reset follows
`fts_reset_proc`: output 0, wait 1 ms, output 1, then `hold_ms` if non-zero.
Level is written to the io register before output-enable, matching
`msm_gpio_direction_output`. IRQ prepare forces GPIO 39 to input and writes the
Kona width-2 falling encoding (detection 2, polarity 1, target KPSS 3, raw
status left set) into `0x527008`. The summary enable bit is left clear. Ack
writes status bit 0 to 0 because this pingroup does not set `intr_ack_high`.
Falling-edge plus oneshot comes from the focaltech source overwriting the DT
flags. The live IRQ type was `edge`; polarity was not exposed. Oneshot is not
a TLMM bit. No wake register is written.

## Live pin and IRQ check

Read-only check on the Phase 0 phone (`ro.product.device=alioth`,
`M2012K11AC`, slot `_a`) while the screen was awake. No TLMM/GCC/SE register
was written, no GPIO was exported, and no SPI transaction was issued. SELinux
was enforcing at the start. It was set permissive only long enough to try a
read-only `devmem`, then restored to enforcing; the temporary device node was
removed. That read failed with `ENXIO`: this kernel has no `/dev/mem` driver.
`debugfs` is also not registered, so the TLMM ctl/io words (mux, drive, bias)
are still unread.

`gpioinfo gpiochip0` (`f000000.pinctrl`, 180 lines) reported:

- GPIO 8, 9, 10, and 11: unused by gpiolib, input, active-high. That is
  consistent with pinctrl ownership and does not show whether the mux is
  `qup4` or gpio. It does not identify MISO, MOSI, or clock.
- GPIO 33: consumer `fts_reset_gpio`, output, active-high, in use.
- GPIO 39: consumer `fts_irq_gpio`, input, active-high, in use.

`/sys/kernel/irq/395` names the action `fts_ts`, chip `msmgpio`, hwirq 39,
type `edge`. `/proc/interrupts` showed 8980 deliveries on CPU 0 and no
unhandled count. Wakeup is disabled. Edge polarity is not exposed here. The
Kosminor focaltech source overwrites the DT flags with falling-edge plus
oneshot; that remains source corroboration, not a live polarity read.

The SPI controller at `990000.spi` was runtime-suspended during the check, and
`dmesg` was full of `spi_geni_suspend` / `fts_pm_suspend` pairs even though
the display was awake. A later ctl read has to record that runtime state: the
sleep pinctrl, not the active one, may be what is programmed while the bus is
suspended. SE registers were not read, because the bus clock may be gated.

```sh
gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_se4_clock_test.c \
  kernel/bsd/dev/alioth/alioth_se4_clock.c -o /tmp/alioth_se4_clock_test && \
  /tmp/alioth_se4_clock_test
clang -std=c11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined \
  -fno-omit-frame-pointer tests/alioth_se4_clock_test.c \
  kernel/bsd/dev/alioth/alioth_se4_clock.c -o /tmp/alioth_se4_clock_test_san && \
  /tmp/alioth_se4_clock_test_san
gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_tlmm_test.c \
  kernel/bsd/dev/alioth/alioth_tlmm.c -o /tmp/alioth_tlmm_test && \
  /tmp/alioth_tlmm_test
clang -std=c11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined \
  -fno-omit-frame-pointer tests/alioth_tlmm_test.c \
  kernel/bsd/dev/alioth/alioth_tlmm.c -o /tmp/alioth_tlmm_test_san && \
  /tmp/alioth_tlmm_test_san
gcc -std=c11 -Wall -Wextra -Werror -pedantic tests/alioth_fts_gpio_test.c \
  kernel/bsd/dev/alioth/alioth_fts_gpio.c -o /tmp/alioth_fts_gpio_test && \
  /tmp/alioth_fts_gpio_test
clang -std=c11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined \
  -fno-omit-frame-pointer tests/alioth_fts_gpio_test.c \
  kernel/bsd/dev/alioth/alioth_fts_gpio.c -o /tmp/alioth_fts_gpio_test_san && \
  /tmp/alioth_fts_gpio_test_san
```

## Remaining Phase 1 work

- Live DT on this phone, read only, matches the board facts already in the host
  code: SE4 `0x990000`/`0x4000`, clocks 96/132/133, device max 10 MHz, GPIO 33
  active-high reset, GPIO 39 IRQ, `ldoc1` fixed at 1.8 V, `ldoc10` init 3.0 V
  with max 3.3 V, `apps_rsc` drv-2 at `0x18220000` with TCS offset `0xd00`,
  cmd-db at `0x80860000`/`0x20000`. GPIO 8/9/10 are one `qup4` group; the DT
  still does not name them. The IRQ specifier is `<39 0x2008>`. Its low nibble
  is `IRQ_TYPE_LEVEL_LOW`; bit 13 is undefined in this kernel's headers. The
  installed `fts_ts` IRQ remains type `edge` because the driver overwrites the
  flags. Do not treat either as a measured wire polarity.
- GPIO 33 is the live reset output and GPIO 39 is the live edge IRQ. Bus
  signal order is still unknown: this kernel exposes neither debugfs nor
  `/dev/mem`, so mux/drive/bias were not read. Do not assign GPIO 8/9/10 from
  the legacy K40 overlay unless a later probe distinguishes them. Do not read
  the SE window while its runtime status is suspended.
- GPIO 33 reset and GPIO 39 falling-edge setup now have a host-tested sequencer.
  It is not called from XNU and has not touched the phone. Next supply step: wire
  the host-validated CMD DB resolver into XNU, resolve `ldoc1` / `ldoc10`
  dynamically, then validate RPMh transactions. Do not assume addresses from a
  different PMIC or board.
- Add the XNU thread, `bsd/conf/files` and boot-init integration, and lifecycle
  handling for return to the loader. Then build and test touch delivery on hardware.
- Run `51579795997` repeated the pinned k60pro build and linked it. That artifact
  is a BCM2837 toolchain proof, not an Alioth image. Do not copy it into the DSU
  and do not boot it. An Alioth image still needs this board layer inside an
  xnu-12377 tree.
- LZBITMAP inflate is proven on one SystemOS file, not on a loader volume.
  `7z` 26.06 exits 2 with `Unsupported Method` but still writes the empty file
  plus `com.apple.decmpfs` and `com.apple.ResourceFork`. For
  `localizedStrings.js` the decmpfs header is `fpmc`, type 14, uncompressed
  size 487. HakiOS `unzbm` (`eafer/libzbitmap`) inflated that resource fork to
  487 UTF-8 bytes and removed the attribute files. Extracted Apple contents
  stay out of this repo. The OS root is mostly `ZLIB-rsrc` / `COPY-attr`, not
  ZBM. Inflation does not assemble a loader-readable volume.
- Build an Alioth image from the exact XNU 12377 adaptation. The pinned k60pro tree has now linked on macOS; this board layer is not in that tree. The referenced
  `xnu26/build-macos.sh` flow expects Xcode; this Linux host has Clang 23.1.7, `ld64.lld`,
  and Theos' iPhoneOS 16.5 SDK but no Xcode. A separate HakiOS Linux build flow targets
  XNU 12377 with that SDK, but it uses a different patch/overlay stack and is not yet a
  validated drop-in build path for this Alioth adaptation. A retry with a temporary Clang
  wrapper that drops only unsupported `-mno-implicit-sme` and the matching MIG compiler reached
  header generation, then stopped because the host IIG shim has no 12377-generated
  `IOExtensiblePaniclog` header. No kernel object or linked image was produced; the unsupported
  IIG workaround is not to be guessed or silently stubbed.
- The phone's DSU now holds the 23G90 images and is disabled. `system_gsi` is
  15 GiB: OS root at offset 0 (9,758,048,256 bytes), SystemOS cryptex immediately
  after it (5,261,754,368 bytes), then zeros. `userdata_gsi` is the 2 GiB
  system-only placeholder. Install and disable both returned 0. The raw
  userdata extents start with the OS-root magic and the cryptex magic at that
  offset. `system_gsi` is 483 extents; a loader with a lower extent cap cannot
  read it. This is not a mounted volume and has not been booted. Do not enable
  the DSU from Android's DSU Loader UI.
- The 23G90 archive metadata and BuildManifest are available. Both selected AEA
  members are CRC-verified and decrypted, and the OS root's `SystemVersion.plist`
  identifies `26.6.2` / `23G90`. The root and SystemOS images still need a
  compatible ZBM/LZBITMAP inspection and loader-compatible assembly; the older
  HakiOS iOS 16.5 rootfs remains an invalid substitute.
- Before any `fastboot boot`, re-check the GPT baseline and obtain explicit authorization
  for that boot attempt. No fastboot command was run in this Phase 1 work.

## Checkpoint: 2026-12-26 (star-ios26-port base)

Kernel base moved to g11930/star-ios26-port + lmi's sleh.c PAC hunk
(`tools/alioth_star_prepare.sh`, workflow `build-alioth-star.yml`). Boot follows the
K90 iOS 26 recipe: md0 = K90 Boot volume + Apple AppOS, md1 = K90 v0.3.4 root with
581 files rebuilt from the user's own 23G90 os.dmg (`tools/alioth_md1_assemble.py`,
all SHA-256 matched) and Alioth's init (`build-alioth-init.yml`,
`tools/alioth_init_patch.py`: OS cryptex from DSU, App from md0, ramfs /private/var).
These images hold Apple files and stay local.

Boot args that matter: `rootdev=md0 root_apfs=ufs_system_gsi launchd_unsecure_cache=1
ufs=2 bootcpu=7 cpus=4 fb_dcs=0 fb_dim=0 fb_flip=0 rwa_software=1 pac_patch=2
pac_patch_delay=60 pac_patch_budget=256`. The kernel drops the loader's `rd=md0`
(`tools/alioth_pe_rdmd0.py`) so launchd runs its boot tasks (fips, usermanagerd).
`fb_dcs/dim/flip` unset killed USB in the framebuffer start. `pac_patch=15
budget=0` corrupted shared-cache text: SpringBoard SIGSEGV loop at one pc.

Result (RAM boot, 6 min, USB alive, no panic): init 18/18 checks, switch_root to
LuckG23G90.V57OS, both cryptexes, Apple launchd, SpringBoard and backboardd running
and checked in, PAC rewrite gate OPEN with 256 instructions patched. Screen black:
backboardd's Metal cannot allocate its BGRA framebuffer ("Mesa would not allocate
... the GPU driver would not allocate", "client-memory copy allocation failed"):
K90's libannibalemetal expects a real Adreno 830 and the star kernel's GPU stub
refuses. Not a Phase 1 pass. GPT unchanged; no flash.

## Checkpoint: 2026-12-27 (runs 15–18)

All four runs used the RAM loader path. The test phone was addressed as ADB
serial `ecde2db4`; before and after run 18 it reported `alioth`, slot `_a`,
and all six primary/backup GPTs matched
[`alioth-phase0-verified/gpt-baseline.txt`](../alioth-phase0-verified/gpt-baseline.txt).
No boot or Darwin partition was flashed.

- Run 15 produced three 10,368,000-byte screenshots, all pixel-black. The
  backboardd/AIR path completed draw, commit, and flush with zero errors and
  seven observed framebuffer swaps, but no sampled surface or panel pixel was
  non-black. This established that completed software work did not mean a
  visible frame.
- Run 16 kept the same XNU kernel and added `triangle_app --layer` in the
  temporary ramdisk. The triangle rendered two frames with zero errors and all
  2,740,500 IOSurface pixels matched the expected colors on both direct readback
  and the driver's `getBytes`. Its CAMetalLayer had no UIKit window or scene, so
  this did not prove compositor presentation. Run 16's `cmdline` did not contain
  `touch_lat=1`; neither the sb26 stall watcher nor the Metal experiment's
  run-loop timing observer was enabled. Their missing logs are not evidence
  that SpringBoard was blocked. The separate post-baseline geometry message was
  also absent.
- Run 17 changed only the payload cmdline by adding `touch_lat=1`; XNU and md1
  hashes stayed identical to run 16. The booted kernel `cmdline:` and launchd
  `boot-args` both contained the switch, and SpringBoard loaded the same 23G90
  sb26 UUID (`02c1e7d1-6ecd-3bf6-86f6-89186f303179`). The stall watcher reported
  installation and the Metal main-loop observer emitted repeated `tl: a`
  records. One long turn lasted about 7.70 seconds near the first-frame period;
  later records show the loop continued to wake. This rules out “no observer
  log because the argument was missing” but does not by itself identify the
  display failure.
- At the first two instrumented swaps, run 17 sampled zero non-black pixels in
  both backboardd's 1125×2436 surface and its 1080×2400 panel target. `P34`
  found no later swap samples in the captured interval. Loader screenshots at
  180, 240, 300, and 360 seconds were each 10,368,000 bytes with one unique
  pixel value (black); the 120-second image showed the loader's `XNULOADER`
  text and Project Silicium `Si` pattern, not an Apple Logo. The scheduled
  `sbmetal26: geometry` line never
  appeared despite `baseline load success`. backboardd logged the Apple Logo
  underlay and overlay, then three `updateOverlay: No explicit screen owner`
  messages after SpringBoard became primary; no overlay removal appeared in the
  captured BootUI log. This makes display ownership/overlay handoff a focused
  next diagnostic, while leaving open whether it is the root cause.
- Run 18 kept the run-17 kernel and md1 (`kernel` SHA-256
  `000df7bfc9cc28c3d84ee869d0825812c168c8128de26390c347128299e8d266`, `md1`
  SHA-256 `79815e44c42ab3fa432ebff5422fbbc2f6a41a84d3d1a473c30a0f6a50c0441`)
  and added only `star_msgprobe=1 star_tdump=1` to the payload cmdline. The
  six read-only thread-dump passes show SpringBoard's main thread (tid 237)
  changing from one thread at pass 1 to six or seven threads thereafter, but
  passes 2–6 keep the same state-1 wait and the same unsymbolized backtrace
  (`pc 0x24bc39ae8`, wait `0xfffffff7005ebfa0`). This proves a live process
  with a stable wait site; it does not prove that SpringBoard's main queue or
  UI startup has completed. backboardd likewise grew from one to 15–23
  threads. The probe is read-only and its six passes were scheduled 90 seconds
  after boot and 60 seconds apart.
- Run 18's first sampled swap was at 164.053 seconds. Both `P34` surface and
  panel samples on swaps 1 and 2 were completely black (0/3969 and 0/4096
  non-black samples). Screenshots at 180, 240, 300, 360, and 420 seconds were
  each 10,368,000 bytes, a single RGBA value (`000000ff`), and share SHA-256
  `0e3a4f25bc4ac4a36ae23edbb41cd7952417741160e77dbcd2f785bd81558b40`. The
  120-second loader frame is the non-black loader screen (SHA-256
  `c5f3f388d1298e0cffdfd52e062593e6847786c5fc884f8a518f97c0090acedc`), not
  SpringBoard.
- Run 18's BootUI log records SpringBoard's system-shell connection and
  `pendingCheckIn: YES`, `systemShellWillBootstrap`, and three
  `updateOverlay: No explicit screen owner` messages. It contains no
  `sb26: boot overlay idle hold ended` and no overlay-removal record; this is
  evidence of an incomplete handoff, not proof that the handoff alone caused
  the black frame. The run stayed in the loader's `running` state through
  about 421 seconds, then the host used the RAM-loader fastboot return path;
  it was not a watchdog-reset trial. Payload SHA-256 is
  `44f085ea351fea940b5f26b24e17483eff9e496b94451cb24c9356e40863efa2`.
- `input26-service` did register and backboardd acquired the main display
  digitizer after about 64.46 seconds. That verifies service attachment only;
  no real finger gesture was performed, so touch acceptance remains open. The
  run-18 host return left Android on `_a`, and both GPT comparisons passed.

Run 17 evidence is under `/tmp/alioth-cyc/star-md17/` (`kernel`, `md1.apfs`,
`payload.bin`, `cmdline.txt`, `run.sh`, and `run/`). SHA-256: kernel
`000df7bfc9cc28c3d84ee869d0825812c168c8128de26390c347128299e8d266`; md1
`79815e44c42ab3fa432ebff5422f2bbc2f6a41a84d3d1a473c30a0f6a50c0441`; payload
`bee4bc481e79bec3ee621d05055d39534076d811e6b71824f6a4ae5946ad9160`; 180/240/300/360 black screenshots share SHA-256
`0e3a4f25bc4ac4a36ae23edbb41cd7952417741160e77dbcd2f785bd81558b40`.

Run 18 evidence is under `/tmp/alioth-cyc/star-md18/` (`kernel`, `md1.apfs`,
`payload.bin`, `cmdline.txt`, `run.sh`, and `run/`). Its six screenshot hashes
and the thread/BootUI records above come from `run/final.bin` and the raw
screenshots; both `gpt-before.txt` and `gpt-after.txt` report that the boot
slot and all six primary/backup GPTs match.

## Checkpoint: 2026-12-28 (run 19)

Run 19 reused run 18's kernel, md1, and payload and ran the RAM loader for its
full 1,200-second observation window. The device was still in the loader's
`running` state at the limit; the host then issued the loader's fastboot reboot
path. ADB returned serial `ecde2db4` as `alioth`, slot `_a`. Both pre- and
post-run GPT checks report that the boot slot and all six primary/backup GPTs
match the Phase 0 baseline. No persistent partition was flashed or written.

- The payload is SHA-256
  `44f085ea351fea940b5f26b24e17483eff9e496b94451cb24c9356e40863efa2`; the
  kernel and md1 match run 18 (`000df7bfc9cc28c3d84ee869d0825812c168c8128de26390c347128299e8d266` and
  `79815e44c42ab3fa432ebff5422fbbc2f6a41a84d3d1a473c30a0f6a50c0441`). The
  120-second frame is the loader's XNULOADER / Project Silicium screen, not the
  Apple Logo. The 16 later raw screenshots from 180 through 1,200 seconds are
  each 10,368,000 bytes (1080×2400 RGBA); every one contains exactly 2,592,000
  copies of `000000ff` and shares SHA-256
  `0e3a4f25bc4ac4a36ae23edbb41cd7952417741160e77dbcd2f785bd81558b40`.
- The first instrumented framebuffer swap was at 169.721 seconds. `P34` sampled
  0/3969 non-black pixels from the 1125×2436 SpringBoard surface and 0/4096
  from the 1080×2400 panel target on the first two swaps. No visible SpringBoard
  frame was established.
- The read-only probe again found SpringBoard PID 29 / TID 237. From pass 2
  onward, the thread repeatedly reported state 1, wait address
  `0xfffffff625b6c6a0`, PC `0x244dc5ae8`, and the same backtrace. The kernel
  slide for this run is `0x11ebc000`; use that value for any symbolication.
  This is a stable wait site, not proof that the UI finished bootstrapping.
- BootUI logged the Apple Logo overlay being added and SpringBoard becoming the
  system shell, followed by three `updateOverlay: No explicit screen owner`
  messages and `Overlay pending or already in place`. No overlay-removal record
  or `sb26: boot overlay idle hold ended` appeared in the captured log. This
  keeps overlay/display-owner handoff as a live diagnostic, without proving it
  caused the black frame.
- Evidence is under `/tmp/alioth-cyc/star-md19/`. The run record includes
  `run/host-run.log`, `run/final.bin`, `run/gpt-before.txt`, `run/gpt-after.txt`,
  `run/shot120.raw`, and `run/shot180.raw` through `run/shot1200.raw`.

Run 20 below built and exercised the opt-in `lsd` target in
`tools/alioth_msgprobe_lsd.py`, selected with `star_msgprobe=1
star_msgprobe_lsd=1`. The lsd sampling continued, but the screen stayed black.
Next isolate the still-ambiguous presentation path using the BootUI owner and
overlay records alongside the existing draw/readback probes. Once a visible
SpringBoard frame is established, perform a real finger drag, then complete two
clean RAM boots with GPT checks before and after each.

## Checkpoint: 2026-12-28 (run 20)

Run 20 used the CI-built lsd-probe kernel for a 600-second RAM-loader
observation on serial `ecde2db4`. It was still in `running` state at 601 seconds;
the host used the loader/fastboot recovery path and ADB returned as `alioth`,
slot `_a`. Both GPT checks report that the boot slot and all six primary and
backup GPTs match the Phase 0 baseline. No partition was flashed or written.

- Build workflow run `52136164806` completed successfully at commit
  `348cc8e20e04004b0340aadf1facbefa497dce1e`. The run 20 kernel SHA-256 is
  `ca0a45ba497bb1511d1dc6817bed78b959ba1cf765f9dc572ed13e31ccc92a9c`; md1
  matches the earlier run at
  `79815e44c42ab3fa432ebff5422fbbc2f6a41a84d3d1a473c30a0f6a50c0441`; payload
  SHA-256 is
  `3d1a9226683c32d06e53b81f570f1a8b37d43a82ad3950da050ac6df80fbcff7`. The
  linked kernel contains `V57AP`, `iPhone18,3`, `t8150`, and
  `star_msgprobe_lsd`.
- The 120-second screenshot is the Project Silicium loader screen. The six
  screenshots from 180 through 600 seconds are each 10,368,000 bytes
  (1080×2400 RGBA), entirely `000000ff`, and share SHA-256
  `0e3a4f25bc4ac4a36ae23edbb41cd7952417741160e77dbcd2f785bd81558b40`. No
  visible SpringBoard frame was established.
- The read-only probe observed `lsd` PID 64 at 3 threads on pass 2, then 6–7
  threads across passes 3–9. SpringBoard PID 29 and backboardd PID 37 remained
  present in the samples. This establishes activity in the sampled processes,
  not successful UI presentation.
- backboardd started a 1125×2436 main display, connected SpringBoard as the
  system shell, and attached the main display digitizer after about 80 seconds.
  BootUI still logged `No explicit screen owner` three times and
  `Overlay pending or already in place`; the capture has no overlay-removal
  record. The final probe log contains repeated lsd denials to escape the CPU
  monitor for a missing entitlement. These records are diagnostic evidence,
  not proof that either condition caused the black frame.
- The lsd-enabled probe does not satisfy the PAC pass criterion: the late log
  continues to report `gate=1` with `pages=0/0` and repeated `traps` counters.
  No real finger drag was attempted because the display never showed UI.
- Evidence is under `/tmp/alioth-cyc/star-md20/`. The run record includes
  `run/host-run.log`, `run/final.bin` (SHA-256
  `64c9389200f110f24cf1772ca98cfa3b123897db17a302884801e63155a42624`),
  `run/gpt-before.txt`, `run/gpt-after.txt`, `run/shot120.raw`, and the six
  black screenshots.

## Checkpoint: 2026-12-28 (run 21)

Run 21 exercised the replacement libannibale-sbmetal-experiment.dylib on
serial ecde2db4 for 600 seconds through the RAM loader. At return, ADB
reported alioth, slot _a; both GPT checks still match the Phase 0 baseline.
No persistent partition was written. The run used kernel SHA-256
ca0a45ba497bb1511d1dc6817bed78b959ba1cf765f9dc572ed13e31ccc92a9c, md1
062d3328cd1254ab0f921c50eb4e4b22609782b46f0275623a849f59c8bb8ecf, and
payload 1ffedee77df2780b2a442a753d97e824a3cf33240f81331651ff6f59051e0ce2.
The experiment dylib SHA-256 is
bc80a5c38e4c2a82e3468b9219d15900c94db563c4ae17619926b7561c9fe026. GitHub
Actions run 52153444451 built it for arm64e PAC00 with SDK 27.3 and minimum
OS 26.6; the guest's strict signature check and Mach-O rehash check passed.

- rwa_software=1 was present in the boot args. SpringBoard and backboardd
  both selected and registered the experiment's softpipe backend. This
  closes the backend-selection question for this image, but does not establish
  a visible frame.
- The 120-second screenshot is the loader screen. Screenshots from 165 through
  600 seconds are 1080×2400 RGBA and all black, with SHA-256
  0e3a4f25bc4ac4a36ae23edbb41cd7952417741160e77dbcd2f785bd81558b40. The
  first two P34 samples found no non-black pixels in either the SpringBoard
  surface or panel target.
- BootUI again logged No explicit screen owner and Overlay pending or
  already in place. SpringBoard logged geometry scheduled delay_s=45, but
  the callback has no execution record. The capture still does not show
  overlay removal or a visible SpringBoard frame, so owner/overlay handoff and
  SpringBoard's main-thread progress remain open diagnostics, not proven root
  causes.
- No real touch was performed while the display was black. Run 21 evidence is
  under /tmp/alioth-cyc/star-md21/, including the root, payload, complete
  log, screenshots, and before/after GPT checks.

## Checkpoint: 2026-12-28 (run 22)

Run 22 tested the replacement libannibale-sbmetal-experiment.dylib on
ecde2db4 for a 600-second RAM-loader observation. It returned to Android as
alioth on slot _a; the before/after checks match for the boot slot and all
six primary and backup GPTs. No persistent partition was written. Inputs
passed verified.sha256: kernel ca0a45ba497bb1511d1dc6817bed78b959ba1cf765f9dc572ed13e31ccc92a9c,
md1 9a89eae345e260fe65e65692adcb0e4ab46d65e2aeda87872800f5110cac0e26, and
payload aae8e5939440f7c73d7463ed13a659599e3e0ac308644e4d5c7e4b32ba6d7f30.
GitHub Actions run 52161054218 built the dylib for arm64e PAC00 with SDK
27.3 and minimum OS 26.6; strict signature verification passed. Its SHA-256
is 3511296a1818e5c182c7afc7a5c399d7988ab1c5a909889e11afffc88e3b0558.

- The 120-second screenshot shows the Project Silicium loader. Screenshots
  at 165 through 600 seconds are 1080×2400 RGBA, all black, and share SHA-256
  0e3a4f25bc4ac4a36ae23edbb41cd7952417741160e77dbcd2f785bd81558b40.
- SpringBoard and backboardd requested and registered the softpipe backend.
  The log records SpringBoard global_async and global_after queue probes
  with main=0, but no main_async or geometry callback execution record.
  SpringBoard logged geometry scheduled at 45 seconds. BootUI again logged
  No explicit screen owner and Overlay pending or already in place.
  These records keep the owner/overlay handoff and main-thread progress open
  as diagnostics; they do not establish a root cause.
- The read-only thread dump repeatedly found SpringBoard PID 29 / TID 237 in
  state 1 at wait address `0xfffffff5062b3100`, with PC `0x23f995ae8` and
  slide `0xca8c000`. Symbolication places the wait in `___ulock_wait2`, with
  callers through LaunchServices `_LSContextInitCommon`, database-context
  setup, and `CCSModuleRepository` availability filtering/update. This is a
  diagnostic wait stack; it does not identify the lock owner or prove the
  cause of the black frame. The raw source is
  `/home/koto/Projects/tmp/hakios-alioth-phase1-run22/run/log600.bin`.
- No real touch was performed while the screen was black. Run evidence is
  under /home/koto/Projects/tmp/hakios-alioth-phase1-run22/, including the
  complete live log, screenshots, and before/after GPT checks.

## Local iPhoneOS 27.3 SDK probe

The SDK is installed at /opt/theos/sdks/iPhoneOS27.3.sdk. Its source is
xybp888/iOS-SDKs tree
43e1f116470b3ca6267ad7af112de061dc983eed; a recursive comparison against
the staged source under /tmp/ios-sdk-27.3-local-test/ found no differences
or broken symlinks. SDKSettings.json identifies iphoneos27.3, version
27.3, with arm64 and arm64e support.

A modules-enabled Theos Foundation smoke target built and linked locally for
`TARGET=iphone:clang:27.3:26.6`, `ARCHS=arm64`. It used host Clang 23.1.7
and a resource-directory shim: `_THEOS_TARGET_SWIFT_RESOURCE_DIR` must name
a directory whose `clang` child resolves to `/usr/lib/clang/23` (the test
used `/home/koto/Projects/tmp/hakios-alioth-phase1-run22/clang23-resource/clang`).
The Mach-O artifact at
`/home/koto/.cache/alioth-phase1-sdk-local-verify-3/smoke/.theos/obj/debug/arm64/sdk27headers`
is arm64, has `LC_BUILD_VERSION` SDK 27.3 / minimum iOS 26.6, and has no
`LC_CODE_SIGNATURE`. This confirms a local arm64 Theos build; it is not an
arm64e or PAC00 result.

This proves one local Theos arm64 build and link for this Foundation smoke
target with the stated overrides. It does not establish general Theos
compatibility or local arm64e link support. The default bundled Clang 13.0.0
configuration rejects the SDK module-map requirement
`found_incompatible_headers__check_search_paths`. System Clang 23.1.7 also
failed when Theos supplied the wrong resource directory; the smoke target
passed after the shim pointed Clang at the real Clang resource directory. A
local arm64e compile completed, but local arm64e linking did not: system LLD
23 reported an invalid relocation in `__DATA,__cfstring`, and Theos LLD 13
rejected the SDK TAPI target `arm64e.x1-ios` and then crashed. The GitHub
Actions Xcode 27.3 guest built and strictly verified the arm64e dylibs used in
runs 21 and 22; those are the arm64e/signature proofs. The smoke source is
under
`/home/koto/Projects/tmp/hakios-alioth-phase1-run22/theos-sdk-smoke-headers/`.

## Checkpoint: 2026-12-28 (run 23)

Run 23 tested the same RAM-loader path on ADB serial `ecde2db4` for 600
seconds. It returned to Android as `alioth`, slot `_a`; the before/after
checks both report that the boot slot and all six primary and backup GPTs
match. No persistent partition was written. The input hashes are recorded in
`/home/koto/Projects/tmp/hakios-alioth-phase1-run23/verified.sha256`: kernel
`ca0a45ba497bb1511d1dc6817bed78b959ba1cf765f9dc572ed13e31ccc92a9c`, md1
`3d7aaae73716056b405acf3457499c634b243284a9021bbd1d2f8d42b378d487`, and
payload `7749710dfd5081324f8ea5ecb86e293b482f2c03a88878452cdd66e83a16d4e5`.
GitHub Actions run
[52177500683](https://github.com/kobe-koto/alioth-ios26/actions/runs/52177500683)
built the experiment dylib for arm64e PAC00 with SDK 27.3 and minimum iOS
26.6; strict signature verification passed. The dylib SHA-256 is
`242942f70224cd1ffe77d4de4c3f49416fdc0eb6c0c6e38e62e57f7574882f9e`.

- The run-23 experiment explicitly skipped SpringBoard's `MTLAddDevice` call
  and retained the baseline device. SpringBoard still logged global queue
  callbacks at 0, 5, 50, and 90 seconds with `main=0`; neither the
  `main_async` probe nor the scheduled geometry callback logged execution.
  Backboardd still requested and adopted the softpipe device. Skipping
  SpringBoard Metal registration therefore did not unblock its main queue.
- Screenshots at 165, 180, 210, 240, 300, 360, 420, 480, 540, and 600
  seconds are 1080×2400 RGBA frames with zero non-black pixels; all share
  SHA-256
  `0e3a4f25bc4ac4a36ae23edbb41cd7952417741160e77dbcd2f785bd81558b40`. The
  120-second capture is the loader screen. No real touch was performed while
  the display was black.
- The read-only thread dumps still show SpringBoard PID 29 / TID 237 waiting
  in the same backtrace shape as run 22, alongside TID 531 waiting on the
  same address. This is consistent with the previously observed
  `___ulock_wait2` / LaunchServices database-context path, but does not
  identify the lock owner or establish the root cause.
- The same probe saw lsd PID 65 / TID 943 burning CPU: the monitor reported
  more than 50% over 180 seconds and 266.55 seconds of lifetime CPU by pass 8.
  Pass 9 recorded that thread in the running state with a backtrace, but the
  current evidence does not resolve its symbols or show that it owns
  SpringBoard's waited-on lock.
- Complete run evidence, including logs, screenshots, identity and GPT
  results, is under
  `/home/koto/Projects/tmp/hakios-alioth-phase1-run23/run/`. Phase 1 remains
  unpassed: SpringBoard's main queue and a visible frame are still unverified.

## Run-23 symbol review and run-24 diagnostic

Review of the run-23 lsd samples against the local 23G90 symbols maps TID 943
through MILaunchServicesDatabaseGatherer, MIBundle, and MIFileManager. This is
a sampled call path, not evidence that lsd owns SpringBoard's waited-on lock
or that the two processes are causally blocked on one another.

The run-23 log also records memorystatus_perform_idle_demotion() timing out
on stuck process 107 [com.apple.MobileInstallationHelp]. Earlier launchd
records identify the service as com.apple.MobileInstallationHelperService.
p_comm is limited by MAXCOMLEN=16, so run 24's opt-in com.apple.Mobile target
matches that truncated process name. This target is a 16-character prefix and
can also match other processes sharing it; the probe logs the matched target
prefix. The idle-demotion warning alone does not connect this helper to the
lsd or SpringBoard wait.

Run 24 is a 180-second RAM-loader diagnostic with
star_msgprobe=1 star_tdump=1 star_msgprobe_lsd=1 star_msgprobe_mi=1. It will
collect SpringBoard, lsd, and MobileInstallation-helper thread dumps around
the probe's 90- and 150-second passes, plus read-only screen captures and the
before/after GPT checks. No touch is planned unless the screen is visibly
rendering; no persistent partition is a write target.

## Checkpoint: 2026-12-28 (runs 25–27)

Runs 25–27 continued the read-only RAM-loader path on ADB serial `ecde2db4`
with `star_msgprobe=1 star_tdump=1 star_msgprobe_lsd=1 star_msgprobe_mi=1`.
Each run observed the loader for 360 seconds, did not touch the black display,
and returned to Android as `alioth` on slot `_a`. The before/after checks for
each run report that the boot slot and all six primary and backup GPTs match
the Phase 0 baseline. No persistent partition was flashed or written.

- Run 25 used GitHub Actions build [52184207478](https://github.com/kobe-koto/alioth-ios26/actions/runs/52184207478) at commit `36a9651b8091a6d34c80ebb6377ea27df39c8620`. Its inputs are kernel
  `898aa7e8a4da1af4c7daf94437294963cf89119b62c7d30770c7e6da9cd5d3a3`, md1
  `3d7aaae73716056b405acf3457499c634b243284a9021bbd1d2f8d42b378d487`, and
  payload `c0e9077d67b3ba9ff37abbb99618757da5b5523ed31719c054106abeef0ab17f`.
  The helper loaded and memorystatus later reported
  `com.apple.MobileInstallationHelp` as stuck, but no
  `StarMsgProbe: === com.apple.Mobil ===` target section appeared.
- Run 26 used build [52187643932](https://github.com/kobe-koto/alioth-ios26/actions/runs/52187643932) at commit `73a276d2f342f156b2129a8d3a63393bc0fff8aa`. Its kernel is
  `17cccab38256f96b90d6e44f8c9072f48e763bb79cbc9e8987e6d1327e18752f`; md1
  and payload are unchanged from run 25. The MobileInstallation target was
  shortened to the 15-character `p_comm` prefix `com.apple.Mobil`; the helper
  still loaded and was later marked stuck, but no helper probe section appeared.
  The sampled targets remained live: pass 2 saw `lsd=3`, `backboardd=22`,
  `SpringBoard=8`, `launchd=4`; later passes saw the same processes with
  changing thread counts.
- Run 27 used build [52190275103](https://github.com/kobe-koto/alioth-ios26/actions/runs/52190275103) at commit `81e719fcb8cc43199abba8c03e17ceda38a9e8a9`, kernel
  `5417737a05e8c777f1074fdc6b2fdfd32ac5056370a22024777d56f5029de25c`, md1
  `3d7aaae73716056b405acf3457499c634b243284a9021bbd1d2f8d42b378d487`, and
  payload `c0e9077d67b3ba9ff37abbb99618757da5b5523ed31719c054106abeef0ab17f`.
  The kernel changed the comparison to the requested prefix length. The log
  shows the helper image load and
  `memorystatus_perform_idle_demotion() timed out stuck process 106
  [com.apple.MobileInstallationHelp], moving to idle band`, but still has zero
  `StarMsgProbe: === com.apple.Mobil ===` sections. Pass 5 sampled
  `lsd=6`, `backboardd=16`, `SpringBoard=7`, and `launchd=5`.

All three runs captured a 10,368,000-byte loader frame at 120 seconds
(SHA-256 `48977aa136a94fe34be9f7be38d5379976e168af51412751caf468e7d3cfad56`)
and entirely black 1080×2400 RGBA frames from 165 through 360 seconds
(SHA-256 `0e3a4f25bc4ac4a36ae23edbb41cd7952417741160e77dbcd2f785bd81558b40`).
The helper was therefore observed loading and being classified as stuck, but
its thread dump and wait-port ownership remain uncollected. SpringBoard's main
queue and a visible frame remain unverified, so Phase 1 is still not passed.

Complete evidence is under
`/home/koto/Projects/tmp/hakios-alioth-phase1-run25/run/`,
`/home/koto/Projects/tmp/hakios-alioth-phase1-run26/run/`, and
`/home/koto/Projects/tmp/hakios-alioth-phase1-run27/run/`; each directory
contains the live/final logs, raw screenshots, identity, and before/after GPT
results.

Run 28's first build from commit `16de0321d649d7a88f5d7083914d50956f1c746c`
(build [52193062025](https://github.com/kobe-koto/alioth-ios26/actions/runs/52193062025))
failed during `Build XNU`: the new fallback called the undeclared C library
function `strstr`; XNU exposes the bounded `strnstr` instead. No kernel from
that build was used and no device boot started. The source has since been
corrected to use `strnstr(exec_image, "MobileInstallation", sizeof(exec_image))`;
a replacement build is required before run 28 can begin.
