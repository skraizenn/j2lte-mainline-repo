# Samsung Galaxy J2 (2015) — SM-J200F (`samsung-j2lte`) Mainline Patches

Linux `6.10-rc7` (`ivoszbg/linux`, branch `v6.10rc7-exynos3475`, commit `dee7e914e7da210366173f88353be8a23eb08754`).

## Contents
- `0001-exynos3475-j2lte-mainline.patch` — kernel diff (`head.S`, `platsmp.c`, `firmware.c`, `clk-exynos3475.c`, `dw_mmc.c`, `dw_mmc-exynos.c`, `power/supply/{Kconfig,Makefile}`, `dwc2/*`)
- `exynos3475-j2lte.dts` — device tree (4-core SMP, microSD, eMMC, WiFi, Bluetooth, touchscreen, gpio_keys, SM5703 fuel gauge, Mali-T720 Panfrost, syscon reboot/poweroff, cmu_dispaud)
- `sm5703_fuelgauge.c` — read-only SM5703 battery fuel gauge driver
- `config-6.10rc7-exynos3475-j2lte` — kernel config (`CONFIG_VMSPLIT_2G=y`, `CONFIG_DRM_PANFROST=y`, `CONFIG_BT_HCIUART_BCM=y`, `CONFIG_BRCMFMAC_SDIO=y`, `CONFIG_FUEL_GAUGE_SM5703=y`)
- `initrd_init` — clean, password-free initramfs script (mounts `/dev/mmcblk0p1` `rw`, disables `j2-powerbtn`)
- `20-touchscreen.conf` — Xorg touchscreen config

## Verified Working
4/4 Cortex-A7 SMP, L1/L2 D-Cache (`TRE=0`, `DACR=0xFFFFFFFF`, keep `TTB_FLAGS_SMP`), microSD R/W, eMMC read (23 GPT partitions), WiFi (`brcmfmac`), Bluetooth (`BCM43438`, `921600` baud), touchscreen (`Zinitix BT431`), hardware buttons (`gpio_keys`), battery gauge (`SM5703`), `reboot`/`poweroff`, Mali-T720 (`panfrost`), Phosh 0.59.

## Also Packaged In
- `pmaports/device/testing/linux-samsung-j2lte-mainline/`
- `pmaports/device/testing/device-samsung-j2lte-mainline/`
- `pmaports/device/testing/firmware-samsung-j2lte/`
