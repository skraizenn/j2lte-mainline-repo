#!/usr/bin/env python3
"""
Power button screen blank/unblank daemon for Samsung Galaxy J2 (SM-J200F).
Listens directly on /dev/input/event6 (gpio_keys.24) for KEY_POWER (116).
"""
import fcntl
import os
import struct
import sys

EV_KEY = 0x01
KEY_POWER = 116
FBIOGET_VSCREENINFO = 0x4600
FBIOPAN_DISPLAY = 0x4606
FBIOBLANK = 0x4611
FB_BLANK_UNBLANK = 0
FB_BLANK_POWERDOWN = 4

BL_PATH = "/sys/class/backlight/panel/brightness"
FB_PATH = "/dev/fb0"
EVENT_FORMAT = "llHHi"
EVENT_SIZE = struct.calcsize(EVENT_FORMAT)


EVIOCGRAB = 0x40044590
_grab_fd = None


def find_input_dev(name_substr, fallback):
    try:
        with open("/proc/bus/input/devices") as f:
            blocks = f.read().split("\n\n")
        for b in blocks:
            if name_substr in b:
                for line in b.splitlines():
                    if line.startswith("H: Handlers="):
                        for tok in line.split():
                            if tok.startswith("event"):
                                return f"/dev/input/{tok}"
    except OSError:
        pass
    return fallback


def find_gpio_keys():
    return find_input_dev("gpio_keys", "/dev/input/event1")


def grab_touch(enable):
    global _grab_fd
    if enable:
        if _grab_fd is None:
            dev = find_input_dev("Zinitix", "/dev/input/event0")
            try:
                _grab_fd = open(dev, "rb")
                fcntl.ioctl(_grab_fd.fileno(), EVIOCGRAB, 1)
            except OSError:
                if _grab_fd is not None:
                    _grab_fd.close()
                    _grab_fd = None
    else:
        if _grab_fd is not None:
            try:
                fcntl.ioctl(_grab_fd.fileno(), EVIOCGRAB, 0)
            except OSError:
                pass
            _grab_fd.close()
            _grab_fd = None


import mmap

BL_POWER_PATH = "/sys/class/backlight/panel/bl_power"
SMEM_LEN = 540 * 960 * 4
_saved_fb = None


def get_fb_size():
    try:
        with open("/sys/class/graphics/fb0/virtual_size") as f:
            w, h = map(int, f.read().strip().split(","))
        with open("/sys/class/graphics/fb0/bits_per_pixel") as f:
            bpp = int(f.read().strip())
        return w * h * (bpp // 8)
    except (OSError, ValueError):
        return SMEM_LEN


def set_screen(on, saved_bl):
    if on:
        grab_touch(False)
        os.system("chvt 7 >/dev/null 2>&1")
        try:
            with open(BL_PATH, "w") as f:
                f.write(str(max(40, saved_bl)))
        except OSError:
            pass
    else:
        grab_touch(True)
        try:
            with open(BL_PATH, "w") as f:
                f.write("0")
        except OSError:
            pass
        os.system("printf '\\033[?25l\\033[2J\\033[H' >/dev/tty2 2>/dev/null; chvt 2 >/dev/null 2>&1")


def main():
    dev = find_gpio_keys()
    screen_on = True
    saved_bl = 220

    with open(dev, "rb") as fd:
        while True:
            data = fd.read(EVENT_SIZE)
            if len(data) < EVENT_SIZE:
                continue
            _, _, ev_type, code, value = struct.unpack(EVENT_FORMAT, data)
            if ev_type == EV_KEY and code == KEY_POWER and value == 1:
                if screen_on:
                    try:
                        with open(BL_PATH) as f:
                            cur = int(f.read().strip())
                            if cur > 0:
                                saved_bl = cur
                    except OSError:
                        pass
                    screen_on = False
                    set_screen(False, saved_bl)
                else:
                    screen_on = True
                    set_screen(True, saved_bl)


if __name__ == "__main__":
    main()
