# Alioth Phase 0：M2012K11AC 实机板级笔记

**Phase 0 只读探针已过门；未启动 XNU，Phase 1 未验收。** 适用范围仅为这台手机与本次 Android 固件。换机或更新固件后重新采集，不能用预置 DTB 覆盖实机数据。

## 证据索引

本地目录 `alioth-phase0-verified/`，采集时间 `2026-12-24T00:03:47+08:00`，GPT 和固件摘要稍后在同一台手机补采。下文 `DT` 为 `alioth-fdt.dts` 行号，`SYS` 为 `runtime-sysfs.txt`，`LOG` 为 `relevant-dmesg.txt`，`FW` 为 `vendor-firmware.txt`。原始包包含设备标识，不提交。

- `device-properties.txt`：`M2012K11AC`，`alioth`，`kona`，`SM8250`，显示版本 `CP2A.260605.016`。`ro.build.version.release` 实报 `17`（首包 `alioth-phase0-20261223-235511/getprop.txt:1133`）；fingerprint 为 `Redmi/alioth/alioth:13/TKQ1.221114.001/V816.0.6.0.TKHCNXM:user/release-keys`。不根据 fingerprint 推断运行系统版本。
- 实机 `/sys/firmware/fdt` 的 SHA-256：`e3edb43d962df2077bd7c18a8b51b474b36095e575cb6e5f0587bc9eb7da2bbd`。两次 DTB 与手机端摘要一致。DT 4–15 的型号为 `Qualcomm Technologies, Inc. xiaomi alioth`。
- 12 GB 档，`memory-and-reserved-memory.txt:1` 的 `MemTotal` 为 `11854468 kB`，不是全物理容量。`/memory/reg` 三段长度为 `0x39900000`、`0x180000000`、`0x140000000`（DT 15）。

## 保留区和 GPU

`/reserved-memory` 的 `#address-cells` 与 `#size-cells` 均为 2（DT 35246–35249）。按大端解码 `reg`，用 `fdtget` 与运行时 `/proc/device-tree/reserved-memory/*/reg` 逐项复核。以下区域均为 `no-map`。

| `/reserved-memory/` 子节点 | 物理起点 | 字节数 | DT `reg` |
| --- | --- | --- | --- |
| `pil_gpu_region@8681a000` | `0x8681a000` | `0x2000` | 35321 |
| `pil_adsp_region@8bb00000` | `0x8bb00000` | `0x2500000` | 35363 |
| `pil_slpi_region@88c00000` | `0x88c00000` | `0x2f00000` | 35356 |
| `pil_camera_region@86200000` | `0x86200000` | `0x500000` | 35293 |

| DT 节点 | `reg-names` | 地址 / 长度 | DT |
| --- | --- | --- | --- |
| `/soc/qcom,kgsl-3d0@3d00000` | `kgsl_3d0_reg_memory` | `0x03d00000 / 0x40000`，chipid `0x06050001` | 33653–33662 |
| `/soc/qcom,gpucc@3d90000` | `cc_base` | `0x03d90000 / 0x9000` | 3786–3789 |
| `/soc/qcom,gmu@3d6a000` | `kgsl_gmu_reg` | `0x03d6a000 / 0x30000` | 34255–34259 |

交接中的 `0x03d91000`、`0x03d7e000` 分别落在上述 GPUCC、GMU 窗口内，偏移 `+0x1000`、`+0x14000`。不能直接当成窗口基址，也不能未核对驱动偏移就替换。

`/soc/qcom,kgsl-hyp` 指定 `a650_zap`（DT 33611–33615）。实机 `/vendor/firmware/` 有 `a650_gmu.bin`（41548 B）、`a650_sqe.fw`（31632 B）及 `a650_zap.{b00,b01,b02,elf,mdt}`（FW 5–11）；文件摘要见 `vendor-firmware.sha256`。**PIL GPU 区只有 8192 B**，不能将整份 ELF、GMU 或 SQE 当成该区的平铺镜像；这里只确认文件与区域，未加载固件。

## 实际面板与 DSI

`/sys/class/drm/card0-DSI-1/panel_info` 选择 `mdss_dsi_k11a_38_08_0a_dsc_cmd`（SYS 19–25）。对应 `/soc/qcom,mdss_mdp@ae00000/qcom,mdss_dsi_k11a_38_08_0a_dsc_cmd`，phandle `0x566`，名字 `xiaomi 38 08 0a cmd mode dsc dsi panel`。面板子节点没有独立 `compatible`；`/soc/qcom,dsi-display-primary` 的 `compatible` 为 `qcom,dsi-display`。其默认 `0x558` 指向模拟面板，不是当前屏（DT 20506–20542、34775–34794）。

- DT 24081–24141：DSI0 / PHY0、命令模式、RGB 24 bpp、四通道 `0123`。TLMM（`/soc/pinctrl@f000000`，DT 12144–12156）GPIO 12 复位，flags `0`，时序低 12 ms → 高 10 ms，关电延时 10 ms；TE 为 GPIO 66。
- `qcom,mdss-dsi-display-timings`：两档皆为 1080×2400，`panel-clockrate=1100000000`，DSC 540×8、每包 2 片、8 bpc / 8 bpp。下表顺序为前肩 / 后肩 / 脉宽。

| 时序 | Hz | 水平 | 垂直 | MDP 传输时间 | DT |
| --- | ---: | --- | --- | ---: | --- |
| `timing@0` | 60 | 16 / 8 / 8 | 600 / 560 / 32 | 14000 µs | 24145–24199 |
| `timing@1` | 120 | 16 / 8 / 8 | 4 / 8 / 4 | 7000 µs | 24202–24257 |

SYS 21–25 列出两档，`dynamic_fps=120`；LOG 1–2 确认 120 Hz、7000 µs。未实测 TE 周期，也未切换刷新率。

## 触摸与按键

**触摸为 SPI，不是 I²C。** SYS 36–43 将 `fts_ts`、`spi:fts` 绑定至 `/soc/spi@990000/focaltech@0`，LOG 3–4 两次报告 ID `0x5652`。无 I²C 地址及 SDA/SCL；`reg=0` 表示 CS0，`vcc_i2c-supply` 是供电属性名。

- DT 28883–28923：QUPv3 SE4 `qcom,spi-geni`，`reg=<0x990000 0x4000>`；`focaltech,fts` 子设备上限 10 MHz，不是控制器的 50 MHz。最多 10 点；坐标范围属性 `<0 0 8640 19200>`，不是已验证的线报文格式。
- `pinctrl-0` 指向 `0x1da` 和 `0x5c1`：GPIO 8/9/10 复用 `qup4`，GPIO 11 是 `ts_cs_active`（DT 16665–16682、18180–18194）。设备树未逐一标出前三根的信号顺序，不按 lmi 分配。
- RESET 为 TLMM GPIO 33，flags `0`；IRQ 为 GPIO 39，原始 flags `0x2008`（DT 12675–12688、28907–28916）。没有独立 ENABLE 属性。`vdd-supply` → `0x2e1` / `pm8150a_l10`，`vcc_i2c-supply` → `0x2d8` / `pm8150a_l1`（DT 6710–6717、6552–6558）。另一个 `touch_vddio_vreg` 的 GPIO 69 / `0x653` 不被 FTS 节点引用，不能当作已证实的使能脚。
- 电源键 / 音量减：`/soc/qcom,spmi@c440000/qcom,pm8150@0/qcom,power-on@800` 的 `qcom,pon_1` / `qcom,pon_2`，Linux code `116` / `114`（DT 4191–4216，SYS 28–35）。音量加：`/soc/gpio_keys/vol_up`，PM8150 GPIO 6（非 TLMM），低有效，code `115`，去抖 32 ms（DT 4257–4265、34835–34842，SYS 54–61）。

## CPU 频点

`/cpus/cpu@*/qcom,freq-domain` 对应 `/soc/qcom,cpufreq-hw` 的三组 EPSS 域（DT 38–264、346–357）。以下来自 `/sys/devices/system/cpu/cpufreq/policy*/{related_cpus,scaling_available_frequencies,cpuinfo_max_freq}`（SYS 1–18），单位 kHz；不是电压表，也不是实测持续频率。

```text
policy0 CPU0–3: 300000 403200 518400 614400 691200 787200 883200 979200 1075200 1171200 1248000 1344000 1420800 1516800 1612800 1708800 1804800
policy4 CPU4–6: 710400 825600 940800 1056000 1171200 1286400 1382400 1478400 1574400 1670400 1766400 1862400 1958400 2054400 2150400 2246400 2342400 2419200
policy7 CPU7:   844800 960000 1075200 1190400 1305600 1401600 1516800 1632000 1747200 1862400 1977600 2073600 2169600 2265600 2361600 2457600 2553600 2649600 2745600 2841600 3187200
```

## QCA6390

- `/soc/qcom,cnss-qca6390@b0000000`（DT 8228–8264）：RC 0，WLAN_EN GPIO 20、SW_CTRL GPIO 124；GPIO 21 是 BT_EN。供电配置 AON/DIG → `pm8150_s6` 950 mV，IO → `pm8150_s4` 1800 mV，RFA1 → `pm8150_s5` 1900 mV，RFA2 → `pm8150a_s8` 1350 mV（DT 6082–6116、6536–6543）。
- `/soc/qcom,pcie@1c00000/pcie0_rp/cnss_pci`（DT 10905–10984）：PERST GPIO 79，WAKE GPIO 81。SYS 75–79：`0000:01:00.0`，`17cb:1101`，`cnss_pci`。该 BDF 的 RID 为 `0x100`，RC0 的 `iommu-map` 第二项 `<0x100 0x46 0x1c01 1>` 映射至 SID `0x1c01`（DT 10944–10945）；不是 RC 的 `0x1c00` 或 IPA WLAN 的 `0x5c1`。
- 实机 `/vendor/firmware_mnt/image/qca6390/` 有 `amss20.bin`、`m3.bin`、`bd_k11a.elf`、`bd_k11agl.elf`、`bd_k11ain.elf`、`bdwlan.elf`、`bdwlan.e*`、`regdb.bin`、`regdb_j11.bin`（FW 50、63–65、71–99）。冷启动采集 `alioth-phase0-coldboot-20261224-010045/cnss-boot-lines.txt`（`2026-12-24T01:00:45+08:00`）：CNSS 报告 `board_id=0xff`；`ueventd` 明确找到 `/vendor/firmware_mnt/image/qca6390/amss20.bin`、`regdb.bin` 和 `m3.bin`；并明确找到 `/vendor/firmware_mnt/image/qca6390/bd_k11a.elf`，随后 CNSS 报告下载该 BDF，大小 `57896` 字节。故本机实际选择的板级 BDF 已证实为 **`bd_k11a.elf`**，不是按型号推测。规范复采中的启动行另存于 `alioth-phase0-phase0-complete-20261224-0103/relevant-dmesg.txt`。`/subsys9/firmware_name=wlan` 仍只是 subsystem 标签。`dumpsys wifi` 的 driver/FW 版本分别为 `5.2.022.12B` / `1.0.1.0.1134.12`。固件摘要清单 SHA-256 为 `4cc6a8ea3136dc626452bec54dcc33feaa14be97aef73df8471a2b5566eaaf36`。

## 分区基线与复核

`2026-12-24T00:13:37+08:00` 启动基线采集，槽 `_a`，`sda` 至 `sdf` 均为 4096 B 逻辑块。主备 GPT 表头及表项 CRC、镜像一致性与区间检查通过；再次读取匹配。`2026-12-24T01:01+08:00` 普通 Android 重启后复核仍匹配，槽仍为 `_a`。有效基线是 `alioth-phase0-verified/gpt-baseline.txt`，SHA-256 `0092d73b15778e0c3f4488dde0a2c0bf5f63fa96362d6b17d585dc8ce34528ff`。早期 `partition-table-baseline.txt` 仅有容量，不能用于比较。

```sh
python3 tools/alioth_gpt.py --check alioth-phase0-verified/gpt-baseline.txt
```

每次启动实验前和回到 Android 后均使用同一基线。哈希覆盖两端 GPT 表头扇区与表项，不包含分区内容、保护 MBR 或 Android 动态分区元数据。所有基线复核均在 Android 下，**不计入**两轮临时启动验收。没有刷写、切槽或创建分区；只执行了一次普通 Android 重启来捕获 CNSS 冷启动日志。
