# Samsung Galaxy J2 (2015) — SM-J200F (`samsung-j2lte`, Exynos 3475) Mainline

Mainline Linux `7.4.0`, based on upstream `torvalds/linux` v7.4
(`87b69755cfd30f028f8f8822a7f1ea88036f7d88`). The kernel patch, device tree,
configuration, and board drivers are maintained in [`linux-7.4/`](linux-7.4/).

## Working (Verified on Real Hardware)
- **4/4 Cortex-A7 SMP cores** (`4 × 52 = 208 BogoMIPS`, 1.3 GHz)
- **Full L1/L2 D-Cache ON** (`CR_C=1`, `SCTLR.TRE=0`, `DACR=0xFFFFFFFF`, keep `TTB_FLAGS_SMP` on `TTBR0`, `CONFIG_VMSPLIT_2G=y`, `986 MiB` RAM, ~0.7s boot)
- **microSD Read + Write** (`mmc_2@13560000` -> `mmc0`, `rw` ext4, `j2_fifo_readq()`, `mci_fifo_writeq()` + `udelay(1)`, `SDMMC_INT_TXDR` masked after TX)
- **Internal eMMC Read** (`mmc_0@13540000` -> `mmc2`, 7.28 GiB, all 23 GPT partitions read-only verified; `MMC_CAP_1_8V_DDR` removed for clean SDR 8-bit mode)
- **WiFi** (`BCM43430/1`, `mmc_1@13550000` -> `mmc1`, `brcmfmac` -> `wlan0`, NetworkManager auto-connect in Phosh)
- **Bluetooth** (`BCM43438`, `serial_1@13810000`, `921600` baud, `clk-exynos3475.c` usermux gate bit `26 -> 12`, `build 0112`, Phosh toggle + Settings + scan)
- **Touchscreen** (`Zinitix BT431`, `i2c_4@13840000`, `0x20`) & **Hardware buttons** (`gpio_keys`: Power, Home, VolUp, VolDown)
- **Battery Fuel Gauge** (`SM5703`, `i2c_6@13860000`, `0x71`, custom read-only driver `sm5703_fuelgauge.c`)
- **Software `reboot` & `poweroff`** (`syscon-reboot` `0x0400`, `syscon-poweroff` `0x330c`)
- **Mali-T720 GPU** (`gpu@11400000`, `panfrost 1.2.0`, `440 MHz`, `/dev/dri/renderD128`)
- **Phosh 0.59** (`simpledrm` + `squeekboard` + `gnome-control-center` with `gsd-rfkill` & `XDG_CURRENT_DESKTOP=Phosh:GNOME`)

## Known Issues / WIP
- **Sensors (`i2c_5@13850000`: `lis2hh12` accel + `cm36672p`/`vcnl4000` proximity)**: **WORKING on Linux `7.4.0`!** (cold-boot automatic; `S2MPU04 LDO23` `1.8V VIO` + `LDO25` `3.3V VLED` enabled in `rtc-s2mpu04.c`, `SM5703 LDO3` `3.0V VDD_SENSOR` enabled in `sm5703_charger.c`, mainline `st_accel_i2c` + `vcnl4000` drivers).
- **SM5703 flashlight/torch LED & vibrator (`sm5703-torch`, `sm5703-vibrator` on `2-0049`)**: **WORKING on Linux `7.4.0`!** (exposed via `/sys/class/leds/` inside `sm5703_charger.c`: `sm5703-torch` brightness `0..31` using `FLEDCNTL4`/`FLEDCNTL1` + `CNTL` flash boost mode, `sm5703-vibrator` `0..1` using `LDOOUT2CNTL` `3.3V`).
- **SM5703 charger status (`sm5703-charger` `2-0049` on `hsi2c@13870000`)**: **WORKING on Linux `7.4.0`!** (`samsung,exynos7-hsi2c`, read-only `sm5703_charger.c`, exposes `online`/`status`/`health`/`input_current_limit`).
- **Hardware RTC (`s2mpu04-rtc` `2-0006` on `hsi2c@104c0000`)**: **WORKING on Linux `7.4.0`!** (`samsung,exynos7-hsi2c`, standalone `rtc-s2mpu04.c`, registered as `/dev/rtc0`, ticks across reboots).
- **USB gadget (`dwc2@13580000`)**: **WORKING on Linux `7.4.0`!** (`0525:a4a2` High-Speed `RNDIS/Ethernet Gadget`, `cdc_ether`, enumerates automatically on cold boot).
  - Exact Exynos 3475 fixes applied:
    - `clk-exynos3475.c`: `CLK_MOUT_PHYCLK_USBOTG_OTG20_PHYCLOCK_USER` (`0x13730220`) gate bit `26 -> 12`.
    - `drivers/usb/dwc2/platform.c`: `dwc2_exynos3475_usb2phy_init()` disables PMU USB2.0 PHY isolation (`0x10460738 |= BIT(0)`), clears `SIDDQ`/`FORCESLEEP`/`FORCESUSPEND`/`OTGDISABLE`/`DP/DMPULLDOWN`/`COMMONONN`, applies stock `PHYPARAM0` tuning (`TXVREFTUNE=0xe`, `TXPREEMPAMPTUNE=0x2`, `SQRXTUNE=0x5`), resets PHY & OTG link, and sets `0x13730220 |= BIT(12)`.
- **Native display (`exynos-drm` `decon@14830000` + `dsi@14800000` + `s6e88a0-ams452ef01`)**:
  - **WORKING on Linux `7.4.0`!** (`/dev/dri/card0`, `DSI-1`, `540×960`, `58mm × 104mm`, continuous page-flips `0x59500000 <-> 0x59700000`, `GIC-0 228` `drm_decon` VSYNC IRQ firing continuously, Phosh 0.59 + Touch verified on real hardware).
  - Exact Exynos 3475 fixes applied:
    - `clk-exynos3475.c`: converted the 5 `CMU_DISPAUD` `USERMUX` clocks (`0x14870200..0x210`) to read-only `FFACTOR(..., 1, 1)` (writing `0x14870200` hangs the bus) and kept `CLK_IGNORE_UNUSED`.
    - `exynos7_drm_decon.c`: switched to `writel_relaxed()`/`readl_relaxed()` (because `arm_heavy_mb()` in `writel()` drops writes to `0x14830000`), write `VIDCON0=0x3` first, restore `win=0` OSD geometry & `WHOLE_X/Y`, keep `VIDINTCON0=0x8801` enabled (`decon_disable_vblank()` no-op), flush CPU cache via `dma_sync_single_for_device()`, keep `DECON` clocks on in suspend, and remove `WINCONx_TRIPLE_BUF_MODE`.
    - `samsung-dsim.c`: keep S-Boot DSIM/PHY state and clocks alive (no-op suspend/resume/init/atomic_enable) to avoid APB bus hangs.
    - `panel-samsung-s6e88a0-ams452ef01.c`: request reset GPIO as `GPIOD_OUT_HIGH`, no-op `prepare()`, use exact `stock_j2lte.dts` timings (`hbp=36, hfp=55, hsa=4, vbp=9, vfp=14, vsa=1, 37490 kHz, 58×104 mm`).
    - `exynos_drm_gem.c`: `EXYNOS_BO_CACHABLE` + `remap_pfn_range(..., vma_get_page_prot(vma))` to prevent `SIGBUS` / alignment traps under `pixman` on non-coherent ARMv7.
- **Charger/MUIC (`SM5703`)**: Hardware charges autonomously; no mainline driver yet.
- **Backlight control**: not reliable. Standard DCS writes timed out (`xfer timed out: 39 06 ... b2 ...`, followed by `backlight DCS update failed: -110`). A polled experiment returned from sysfs writes without confirming panel acceptance; the display turned green/white and gradually dimmed. Avoid the experimental brightness path.
- **Camera**: not ported. Exynos3475 FIMC-IS2 and the sensor pipeline are not integrated; no capture has been verified.
- **Audio**: not ported. COD3025X, S2803X, and ADMA integration remain open.
- **Root on eMMC**: not verified. The eMMC SYSTEM-root test did not reach a usable Phosh session. Logs included `nftables failed to start`; one Phrog run reported `/dev/fuse` missing and `A connection to the bus can't be made`. USB gadget enumerated in one attempt, but the host interface had `NO-CARRIER` and SSH was unavailable. Use the microSD root path for testing.
- **Suspend/resume and extended stability**: not systematically tested.

## Firmware (Not Included in Repo)
Proprietary Broadcom firmware blobs are intentionally excluded from this public repository. Extract them from your own device's stock SM-J200F Android firmware and place them in `/lib/firmware/brcm/` (or package locally with `firmware-samsung-j2lte`):
- `brcmfmac43430-sdio.bin` (WiFi firmware)
- `brcmfmac43430-sdio.txt` (WiFi NVRAM)
- `BCM43430A1.hcd` (Bluetooth patchram, renamed from `bcm43438A1_*.hcd`)

## Linux 7.4.0 Port (`linux-7.4/`)
Full Exynos 3475 + SM-J200F port rebased onto upstream **`torvalds/linux` `v7.4`** (`87b69755cfd30f028f8f8822a7f1ea88036f7d88`).
Verified on real hardware:
- 4/4 Cortex-A7 SMP + L1/L2 D-Cache (`Linux samsung-j2lte 7.4.0-dirty armv7l`)
- microSD R/W (`mmcblk0p1`) and internal eMMC read (`mmcblk2p1..p23`, all 23 GPT partitions)
- WiFi (`BCM43430/1`, `brcmfmac`) and Bluetooth (`BCM43438`, `UP RUNNING`, `build 0112`, 249/249 cmds, 0 errors)
- Touchscreen (`Zinitix BT431`), hardware buttons (`gpio_keys`), battery gauge (`SM5703`), `reboot`/`poweroff`
- Mali-T720 GPU (`panfrost 1.7.0`, `/dev/dri/renderD129`)
- **Native `exynos-drm` (`card0`, `DSI-1`, `DECON` + `DSIM` + `s6e88a0-ams452ef01` + `GIC-0 228` VSYNC IRQ) running Phosh 0.59 + Touch**

## Build and install

Use [`INSTALL.md`](INSTALL.md) for the complete procedure. It builds the Linux
7.4 kernel and Exynos 3475 DTB, embeds the minimal BusyBox initramfs, and
packages `boot_mainline.img` using a BOOT image dumped from your own phone.
The initramfs waits for and mounts the microSD's first partition,
`/dev/mmcblk0p1`, as the root filesystem.

Prepare an `armv7` postmarketOS/Alpine root filesystem separately. As described
in `INSTALL.md`, format the microSD's first partition as ext4 and extract the
root filesystem files onto it; then add locally supplied Broadcom firmware.
The phone reads `/` from that SD partition. Flash only the newly built
`boot_mainline.img` to the `BOOT` partition:

```sh
sudo heimdall flash --BOOT /path/to/boot_mainline.img
```

Do not flash a root image to eMMC. Leave all eMMC partitions untouched,
especially `EFS`, `RADIO`, `CPEFS`, and `m9kefs*`. The exact build, packaging,
SD preparation, and Download Mode commands are in [`INSTALL.md`](INSTALL.md).
