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

The 4 overclock profiles (`safe`, `high`, `max`, `ultra`) are applied cleanly at build time via `patch_oc_tier2.py` in [ayankarmakar913/onclite-oc](https://github.com/ayankarmakar913/onclite-oc).

| Profile | Little (`cpu0–3`) | Big (`cpu4–7`) | GPU (Adreno 506) |
| :--- | :--- | :--- | :--- |
| `safe` | `1.8048 GHz` | `2.016 GHz` | `725 MHz` |
| `high` | `1.8048 GHz` | `2.208 GHz` | `800 MHz` |
| `max` | `2.016 GHz` | `2.208 GHz` | `825 MHz` |
| `ultra` | `2.208 GHz` | `2.208 GHz` | `825 MHz` |

## Upstream Credits

- **Hadad** (`lineage-23.2`, `lineage-24.0`)
- **LineageOS** (`lineage-20`)
- **Baka-SU** (BakaSU `v1.0.0`)
- **JackA1ltman** (SuSFS 4.9 `v2.4.0`)
- **maxsteeel** (NoMount)

## License

This kernel source is distributed under the **GNU General Public License v2.0 (GPL-2.0)**. See [`COPYING`](COPYING) for details.
