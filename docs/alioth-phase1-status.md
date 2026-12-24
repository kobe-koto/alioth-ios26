# Alioth Phase 1 status

**Phase 1 groundwork only. No XNU kernel build, device boot, or Phase 1 acceptance has happened.**
Phase 0 remains the only passed gate; its device-specific evidence is in
[`alioth-phase0-probe.md`](alioth-phase0-probe.md).

## Checkpoint: 2026-12-24

This checkpoint records the current handoff state. It is not a Phase 1 pass:

- Host-side touch, GENI FIFO, CMD DB, and FDT `reg` parser tests pass under strict
  GCC and Clang ASan/UBSan builds; the XNU integration and hardware path remain
  incomplete.
- The selected 23G90 OS and SystemOS AEA members were fetched with ZIP CRC
  validation and decrypted successfully. Both outputs are APFS containers, but a
  loader-compatible assembled volume has not been produced or boot-tested.
- The exact XNU 12377 build attempt reaches generated-header bootstrap and stops
  at the host IIG shim's missing `IOExtensiblePaniclog` output. No fabricated
  header, stub implementation, kernel image, or boot artifact is being treated as
  a workaround.
- No `fastboot` command, partition write, slot change, or device boot was run for
  Phase 1. The GPT baseline remains the pre-experiment reference.

## Kernel baseline

- The required upstream baseline is Apple XNU `xnu-12377.121.6`, peeled commit
  `ac9718fb1af618d5ce8678d0dc6e8a58f252216f`. The tag object and commit are distinct.
- At inspected `k60pro-ios26-adaptation` revision `f819a695aef99f453ba3bfaa92d16bc39bae6ae5`,
  `xnu/` is the older `xnu-8796.121.2` path and `xnu26/` is the
  `xnu-12377.121.6` path. Only the latter is a candidate base; the older path must not
  be used for this port.
- This repository does not yet contain an applied `xnu-12377.121.6` tree or an Alioth
  XNU integration patch. `kernel/bsd/dev/alioth/alioth_touch.c` is still a standalone
  report parser, not an XNU SPI driver.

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

## Remaining Phase 1 work

- Add Alioth-specific GCC vote/root-clock and TLMM setup, then check the legacy
  K40 GPIO mapping against the live pin state or a safe SPI probe.
- Add safe device initialization for GPIO 33 reset, GPIO 39 interrupt, and the two
  supplies. Wire the host-validated CMD DB resolver into XNU, resolve resources
  dynamically, then validate RPMh transactions; do not assume addresses from a
  different PMIC or board.
- Add the XNU thread, `bsd/conf/files` and boot-init integration, and lifecycle
  handling for return to the loader. Then build and test touch delivery on hardware.
- Build with the exact XNU 12377 adaptation. No full-kernel build has completed. The referenced
  `xnu26/build-macos.sh` flow expects Xcode; this Linux host has Clang 23.1.7, `ld64.lld`,
  and Theos' iPhoneOS 16.5 SDK but no Xcode. A separate HakiOS Linux build flow targets
  XNU 12377 with that SDK, but it uses a different patch/overlay stack and is not yet a
  validated drop-in build path for this Alioth adaptation. A retry with a temporary Clang
  wrapper that drops only unsupported `-mno-implicit-sme` and the matching MIG compiler reached
  header generation, then stopped because the host IIG shim has no 12377-generated
  `IOExtensiblePaniclog` header. No kernel object or linked image was produced; the unsupported
  IIG workaround is not to be guessed or silently stubbed.
- The 23G90 archive metadata and BuildManifest are available. Both selected AEA
  members are CRC-verified and decrypted, and the OS root's `SystemVersion.plist`
  identifies `26.6.2` / `23G90`. The root and SystemOS images still need a
  compatible ZBM/LZBITMAP inspection and loader-compatible assembly; the older
  HakiOS iOS 16.5 rootfs remains an invalid substitute.
- Before any `fastboot boot`, re-check the GPT baseline and obtain explicit authorization
  for that boot attempt. No fastboot command was run in this Phase 1 work.
