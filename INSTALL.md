# Installation Guide — Samsung Galaxy J2 (2015, SM-J200F / `samsung-j2lte`)

This guide walks you through building and flashing mainline **Linux `7.4`** (`torvalds/linux` `v7.4`, commit `87b69755cfd30f028f8f8822a7f1ea88036f7d88`) with an embedded minimal initramfs that boots a **postmarketOS / Alpine `armv7`** rootfs from a microSD card.

> [!CAUTION]
> **Back up your device before flashing.** Always keep a copy of your own stock `BOOT` partition (`boot.emmc.win` or `boot.img`) and `EFS` backup. **Never** write to or erase `EFS`, `RADIO`, `CPEFS`, or `m9kefs*` partitions.

---

## 1. Prerequisites

### Hardware
- Samsung Galaxy J2 (2015) — **SM-J200F** (`samsung-j2lte`, Exynos 3475, `armv7`)
- USB data cable
- microSD card (8 GB or larger; all existing data on the card will be erased)
- Your own device's stock `BOOT` partition dump (`boot.emmc.win` or `boot.img`), dumped via TWRP or Heimdall

### Host PC (Ubuntu / Debian)
```bash
sudo apt update
sudo apt install -y \
  git python3 heimdall-flash gcc-arm-linux-gnueabihf \
  bc bison flex libssl-dev perl xz-utils build-essential
```

### Proprietary Firmware (Extract from Your Own Stock ROM)
Broadcom WiFi and Bluetooth firmware blobs are **not** included in this repository. Extract the following files from your own SM-J200F stock firmware:
- `brcmfmac43430-sdio.bin` (WiFi firmware)
- `brcmfmac43430-sdio.txt` (WiFi NVRAM)
- `BCM43430A1.hcd` (Bluetooth patchram; rename from `bcm43438A1_*.hcd`)

---

## 2. Clone Repositories

```bash
mkdir -p ~/samsungj2 && cd ~/samsungj2
git clone https://github.com/skraizenn/j2lte-mainline-repo.git
git clone --depth 1 --branch v7.4 https://github.com/torvalds/linux.git linux-7.4
```

---

## 3. Apply Kernel Patch and Copy Board Files

```bash
cd ~/samsungj2/linux-7.4
git apply ../j2lte-mainline-repo/linux-7.4/0001-exynos3475-j2lte-linux-7.4.patch

cp ../j2lte-mainline-repo/linux-7.4/exynos3475-j2lte.dts    arch/arm/boot/dts/samsung/
cp ../j2lte-mainline-repo/linux-7.4/exynos3475.dtsi         arch/arm/boot/dts/samsung/
cp ../j2lte-mainline-repo/linux-7.4/exynos3475-pinctrl.dtsi arch/arm/boot/dts/samsung/
cp ../j2lte-mainline-repo/linux-7.4/exynos3475.h            include/dt-bindings/clock/exynos3475.h
cp ../j2lte-mainline-repo/linux-7.4/clk-exynos3475.c        drivers/clk/samsung/
cp ../j2lte-mainline-repo/linux-7.4/rtc-s2mpu04.c           drivers/rtc/
cp ../j2lte-mainline-repo/linux-7.4/sm5703_charger.c        drivers/power/supply/
cp ../j2lte-mainline-repo/linux-7.4/sm5703_fuelgauge.c      drivers/power/supply/

mkdir -p out
cp ../j2lte-mainline-repo/linux-7.4/config-7.4-exynos3475-j2lte out/.config
```

---

## 4. Prepare the Embedded Minimal Initramfs (`initrd_min`)

The kernel config embeds a tiny BusyBox initramfs that mounts the microSD rootfs (`/dev/mmcblk0p1`) and switches into OpenRC:

```bash
mkdir -p ~/samsungj2/initrd_min/{bin,sbin,dev,proc,sys,usr/bin,usr/sbin}
```

Place a static `armv7` `busybox` binary at `~/samsungj2/initrd_min/bin/busybox`, make it executable (`chmod +x`), and create an executable `~/samsungj2/initrd_min/init`:

```sh
#!/bin/sh
/bin/busybox mount -t proc proc /proc
/bin/busybox mount -t sysfs sys /sys
/bin/busybox mount -t devtmpfs dev /dev
[ -c /dev/console ] || /bin/busybox mknod -m 600 /dev/console c 5 1
[ -c /dev/tty0 ] || /bin/busybox mknod -m 600 /dev/tty0 c 4 0
exec </dev/console >/dev/console 2>&1

i=0
SD_DEV=""
while [ -z "$SD_DEV" ] && [ "$i" -lt 6 ]; do
	if [ -b /dev/mmcblk0p1 ]; then
		SD_DEV="/dev/mmcblk0p1"
		break
	fi
	/bin/busybox sleep 1
	i=$((i + 1))
done

if [ -z "$SD_DEV" ]; then
	echo "ERROR: /dev/mmcblk0p1 not found!"
	while true; do /bin/busybox sleep 60; done
fi

/bin/busybox mkdir -p /newroot
/bin/busybox mount -t ext4 -o rw,relatime "$SD_DEV" /newroot || {
	echo "ERROR: failed to mount $SD_DEV"
	while true; do /bin/busybox sleep 60; done
}

/bin/busybox mount -t tmpfs -o mode=0755,nosuid,nodev tmpfs /newroot/run 2>/dev/null
/bin/busybox mount -t tmpfs -o mode=1777,nosuid,nodev tmpfs /newroot/tmp 2>/dev/null

# Override /etc/init.d/root to avoid circular dependency with OpenRC localmount
/bin/busybox cat > /newroot/run/root.init <<'EOF'
#!/sbin/openrc-run
depend() {
	provide root
}
start() {
	return 0
}
EOF
/bin/busybox chmod 755 /newroot/run/root.init
/bin/busybox mount --bind /newroot/run/root.init /newroot/etc/init.d/root

/bin/busybox mount --move /proc /newroot/proc
/bin/busybox mount --move /sys /newroot/sys
/bin/busybox mount --move /dev /newroot/dev

exec /bin/busybox switch_root /newroot /sbin/init
```

```bash
chmod +x ~/samsungj2/initrd_min/init
```

Update `CONFIG_INITRAMFS_SOURCE` in `~/samsungj2/linux-7.4/out/.config` to match your own path:

```text
CONFIG_BLK_DEV_INITRD=y
CONFIG_INITRAMFS_SOURCE="/home/<YOUR_USER>/samsungj2/initrd_min"
CONFIG_CMDLINE="console=tty0 loglevel=4 clk_ignore_unused pd_ignore_unused"
CONFIG_CMDLINE_FORCE=y
```

---

## 5. Build the Kernel and Device Tree

```bash
cd ~/samsungj2
make -C linux-7.4 ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- O=out olddefconfig
make -C linux-7.4 ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- O=out -j$(nproc) zImage samsung/exynos3475-j2lte.dtb
```

Outputs:
- `linux-7.4/out/arch/arm/boot/zImage`
- `linux-7.4/out/arch/arm/boot/dts/samsung/exynos3475-j2lte.dtb`

---

## 6. Pack `boot_mainline.img` (S-Boot Format)

Copy your stock `boot.emmc.win` (or `boot.img`) into `~/samsungj2/`, then run:

```bash
cd ~/samsungj2
python3 - <<'EOF'
import struct, hashlib

out_path = "boot_mainline.img"
base = "linux-7.4/out/arch/arm/boot/"
zimg = open(base + "zImage", "rb").read()
dtb = open(base + "dts/samsung/exynos3475-j2lte.dtb", "rb").read()
stock = open("boot.emmc.win", "rb").read()

hdr = bytearray(stock[:2048])
k, ka, r, ra, s, sa, ta, ps, dts, osv = struct.unpack("<10I", hdr[8:48])
al = lambda n: (n + ps - 1) // ps * ps
off_s = ps + al(k) + al(r)
off_dt = off_s + al(s)
second = stock[off_s:off_s + s]
dt = stock[off_dt:off_dt + dts]

# Appended DTB; ramdisk size = 0 (initramfs is built into zImage)
kernel = zimg + dtb
struct.pack_into("<I", hdr, 8, len(kernel))
struct.pack_into("<I", hdr, 16, 0)

sha = hashlib.sha1()
for b, n in ((kernel, len(kernel)), (b"", 0), (second, s)):
    sha.update(b)
    sha.update(struct.pack("<I", n))
if dts:
    sha.update(dt)
    sha.update(struct.pack("<I", dts))
hdr[576:608] = sha.digest().ljust(32, b"\0")

pad = lambda b: b if len(b) % ps == 0 else b + b"\0" * (ps - len(b) % ps)
open(out_path, "wb").write(
    bytes(hdr) + pad(kernel) + pad(second) + pad(dt) + b"SEANDROIDENFORCE"
)
print(f"Wrote {out_path} (zImage={len(zimg)} B, dtb={len(dtb)} B)")
EOF
```

---

## 7. Prepare the microSD Card (Rootfs)

> [!WARNING]
> Double-check the microSD device name with `lsblk` before formatting. Replace `/dev/sdX1` with the actual partition on your microSD card.

1. Create a single Linux partition (`ext4`) on the microSD card (it will appear as `/dev/mmcblk0p1` on the phone):
   ```bash
   sudo mkfs.ext4 -L pmOS_root /dev/sdX1
   sudo mount /dev/sdX1 /mnt
   ```
2. Extract your **postmarketOS / Alpine `armv7`** rootfs (e.g., Phosh) into `/mnt/`.
3. Copy your extracted Broadcom WiFi/BT firmware files:
   ```bash
   sudo mkdir -p /mnt/lib/firmware/brcm
   sudo cp brcmfmac43430-sdio.bin brcmfmac43430-sdio.txt BCM43430A1.hcd /mnt/lib/firmware/brcm/
   ```
4. Sync and unmount:
   ```bash
   sync && sudo umount /mnt
   ```

---

## 8. Flash and Boot

1. Insert the prepared microSD card into the phone.
2. Boot the phone into **Download Mode**: hold **Volume Down + Home + Power**, then press **Volume Up** to confirm.
3. Flash only the `BOOT` partition:
   ```bash
   sudo heimdall flash --BOOT ~/samsungj2/boot_mainline.img
   ```
4. The phone will reboot automatically, mount `/dev/mmcblk0p1`, and start OpenRC + your desktop environment.

---

## Alternative: `pmbootstrap` Packages

If you prefer building with `pmbootstrap`, this repository also includes `pmaports` definitions under:
- `pmaports/device/testing/device-samsung-j2lte-mainline/`
- `pmaports/device/testing/linux-samsung-j2lte-mainline/`
