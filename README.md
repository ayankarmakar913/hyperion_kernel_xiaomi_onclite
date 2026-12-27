# Hyperion Kernel Source (`onclite` / `onc`)

Custom **Linux 4.9.337** kernel source tree for **Xiaomi Redmi 7 / Y3 (`onclite` / `onc`, Qualcomm SDM632)**.

- **Flashable Releases & Downloads:** [ayankarmakar913/onclite-kernels](https://github.com/ayankarmakar913/onclite-kernels/releases)
- **Build Workflows & Overclock Profiles:** [ayankarmakar913/onclite-oc](https://github.com/ayankarmakar913/onclite-oc)

## Branches

| Branch | Android Version | Upstream Base | Defconfig |
| :--- | :--- | :--- | :--- |
| **`lineage-23.2`** *(default)* | Android 14–16 | Hadad `lineage-23.2` | `onc-perf_defconfig` |
| **`lineage-24.0`** | Android 17 | Hadad `lineage-24.0` | `onc-perf_defconfig` |
| **`lineage-20`** | Android 13 | LineageOS `lineage-20` | `onclite-perf_defconfig` |

## Integrated Features

- **Root & Stealth:** BakaSU `v1.0.0` + SuSFS 4.9 `v2.4.0` + NoMount
- **Containers:** DroidSpaces (namespaces, cgroups, overlayfs, netfilter, SYSVIPC, MEMCG)
- **CPU & Scheduler:** `schedutil` default + `interactive` governor, `CONFIG_WQ_POWER_EFFICIENT_DEFAULT=y`, `CONFIG_CPU_BOOST=y`
- **Memory & VM:** `vm_swappiness=100`, `sysctl_vfs_cache_pressure=80`, RAM-based `extra_free_kbytes` (4 / 8 / 12 MB), zRAM (`lz4` default, `zstd`)
- **GPU & Display:** Adreno Idler (`DEVFREQ_GOV_QCOM_ADRENO_TZ`), tuned `msm_adreno_tz` thresholds, KCAL display color control, Backlight Dimmer (default off)
- **Audio & Power:** Sound Control (`sdm660_cdc`), Boeffla Wakelock Blocker
- **Networking & Filesystems:** TCP `BBR`/`Westwood`/`HTCP`, `MAC80211`/`CFG80211`, `F2FS`, `NTFS` RW, `ISO9660`, `UDF`, `SquashFS`, `HFS`/`HFS+`, `BTRFS` (`EXFAT_FS` & `WIREGUARD` on `lineage-23.2` and `lineage-24.0`)
- **USB & Input:** USB HID gadget (`configfs`), ACM, RNDIS/MBIM/QMI/Ethernet adapters, `xpad`, `joydev`
- **Debug Trim:** `CONFIG_DEBUG_INFO`, `CONFIG_SCHEDSTATS`, `CONFIG_IPC_LOGGING`, `CONFIG_CPU_FREQ_STAT_DETAILS`, `CONFIG_PRINTK_TIME`, and `CONFIG_SCHED_DEBUG` disabled

## Overclock Profiles

CPU is kept at **stock `1.8048 GHz` (`1804800 kHz`, no CPU overclock)** on both Cluster 0 and Cluster 1 across all 4 profiles (SDM632 clusters are hardware-clamped at `1804.8 MHz`). GPU overclocking is applied at build time via `apply_oc.py` (`GPLL3` divide-by-2, corner `7`, VCO `1.0–2.0 GHz` untouched):

| Profile | CPU (`cpu0–7`) | GPU (Adreno 506) | `GPLL3` Rate | Notes |
| :--- | :--- | :--- | :--- | :--- |
| `safe` | `1.8048 GHz` (stock) | `800 MHz` (+10.3%) | `1.60 GHz` | Recommended safe daily OC |
| `high` | `1.8048 GHz` (stock) | `825 MHz` (+13.8%) | `1.65 GHz` | Recommended max daily OC |
| `max` | `1.8048 GHz` (stock) | `840 MHz` (+15.9%) | `1.68 GHz` | Thermal / silicon-lottery sensitive |
| `ultra` | `1.8048 GHz` (stock) | `850 MHz` (+17.2%) | `1.70 GHz` | Experimental / golden-chip only |

## Upstream Credits

- **Hadad** (`lineage-23.2`, `lineage-24.0`)
- **LineageOS** (`lineage-20`)
- **Baka-SU** (BakaSU `v1.0.0`)
- **JackA1ltman** (SuSFS 4.9 `v2.4.0`)
- **maxsteeel** (NoMount)

## License

This kernel source is distributed under the **GNU General Public License v2.0 (GPL-2.0)**. See [`COPYING`](COPYING) for details.
