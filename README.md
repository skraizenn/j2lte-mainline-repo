# Samsung Galaxy J2 (2015) — SM-J200F (`samsung-j2lte`, Exynos 3475) Mainline

Mainline Linux `6.10-rc7` (`ivoszbg/linux`, `dee7e914e7da210366173f88353be8a23eb08754`).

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
- **USB gadget (`dwc2@13580000`)**: 16-bit UTMI (`USBTRDTIM=5`). Chirp + `SETUP` DMA (`GET_DESCRIPTOR`) + `EP0 IN` DMA into TX FIFO (`DTXFSTS=0x2fb`, +20 B) all work; host gets `error -71 (EPROTO)` in both HS and FS before TX leaves FIFO (`DIEPINT=0xc0`, `PKTCNT=1`).
- **Native display (`exynos-drm` `decon@14830000` + `dsi@14800000` + `s6e88a0-ams452ef01`)**:
  - `cmu_dispaud` (`0x14870000`, usermux gate bit `26 -> 12` fixed in `clk-exynos3475.c`) works cleanly.
  - `decon@14830000` matches `samsung,exynos7580-decon` (`VIDW_BUF_START=0x880`, clocks `137.5/137.5/45.8/37.5 MHz`, `GIC_SPI 196` IRQ 228).
  - Panel: `s6e88a0-ams452ef01` (`540×960`, `gpd0-5` power, `gpd2-2` reset).
  - `decon_clear_channels()` turns off S-Boot scanout; `exynos_drm_bind` hangs at Samsung logo without serial UART debug.
- **Charger/MUIC (`SM5703`)**: Hardware charges autonomously; no mainline driver yet.

## Firmware (Not Included in Repo)
Proprietary Broadcom firmware blobs are intentionally excluded from this public repository. Extract them from your own device's stock SM-J200F Android firmware and place them in `/lib/firmware/brcm/` (or package locally with `firmware-samsung-j2lte`):
- `brcmfmac43430-sdio.bin` (WiFi firmware)
- `brcmfmac43430-sdio.txt` (WiFi NVRAM)
- `BCM43430A1.hcd` (Bluetooth patchram, renamed from `bcm43438A1_*.hcd`)

## Linux 7.4.0 Port (`linux-7.4/`)
Full Exynos 3475 + SM-J200F port rebased onto upstream **`torvalds/linux` `v7.4`** (`87b69755cfd30f028f8f8822a7f1ea88036f7d88`).
Verified on real hardware:
- 4/4 Cortex-A7 SMP + L1/L2 D-Cache (`Linux samsung-j2lte 7.4.0-dirty #1 SMP PREEMPT armv7l`)
- microSD R/W (`mmcblk0p1`) and internal eMMC read (`mmcblk2p1..p23`, all 23 GPT partitions)
- WiFi (`BCM43430/1`, `brcmfmac`) and Bluetooth (`BCM43438`, `UP RUNNING`, `build 0112`, 249/249 cmds, 0 errors)
- Touchscreen (`Zinitix BT431`), hardware buttons (`gpio_keys`), battery gauge (`SM5703`), `reboot`/`poweroff`
- Mali-T720 GPU (`panfrost`, `/dev/dri/renderD128`) and Phosh 0.59
