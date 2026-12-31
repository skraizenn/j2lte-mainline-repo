# postmarketOS device package: Samsung Galaxy J2 mainline

Device package metadata for the SM-J200F (Exynos 3475). The latest recorded
hardware status and known issues are in the repository [README](../../../../README.md).

The device package depends on `linux-samsung-j2lte-mainline`. The kernel
package recipe now targets the hardware-tested Linux 7.4 port. Its patch
applies cleanly to the pinned upstream source archive, and the package builds.
For the documented install, build the BOOT image and postmarketOS rootfs from
source, then place the rootfs on the microSD card's first ext4 partition. The
boot path mounts `/dev/mmcblk0p1`; do not install the rootfs to an eMMC
partition. See the repository [installation guide](../../../../INSTALL.md).

Broadcom firmware is supplied separately under `/lib/firmware/brcm/`; firmware
blobs and Wi-Fi credentials must not be committed to this repository.
