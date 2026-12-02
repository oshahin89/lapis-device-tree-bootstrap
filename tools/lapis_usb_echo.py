#!/usr/bin/env python3
"""Verify a single echo or getvar round trip with the Lapis USB probe."""

import argparse
import ctypes
import fcntl
import os
from pathlib import Path
import re
import struct
import time


class BulkTransfer(ctypes.Structure):
    _fields_ = [
        ("endpoint", ctypes.c_uint),
        ("length", ctypes.c_uint),
        ("timeout", ctypes.c_uint),
        ("data", ctypes.c_void_p),
    ]


def usb_ioctl(direction, number, size):
    # Linux asm-generic ioctl encoding (x86-64 and arm64 hosts).
    return (direction << 30) | (size << 16) | (ord("U") << 8) | number


def transfer(fd, endpoint, buffer, length):
    request = BulkTransfer(endpoint, length, 3000, ctypes.addressof(buffer))
    command = usb_ioctl(3, 2, ctypes.sizeof(request))
    return fcntl.ioctl(fd, command, bytearray(bytes(request)))


def wait_for_probe(port, seconds):
    node = Path("/sys/bus/usb/devices") / port
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        try:
            identity = (node / "idVendor").read_text().strip(), (node / "idProduct").read_text().strip()
            if identity == ("1209", "0001"):
                bus = int((node / "busnum").read_text())
                device = int((node / "devnum").read_text())
                device_path = Path(f"/dev/bus/usb/{bus:03}/{device:03}")
                if device_path.exists() and (node / "bConfigurationValue").read_text().strip() == "1":
                    # The interface directory is a sibling of the device's,
                    # e.g. /sys/bus/usb/devices/1-4:1.0 (not node/1-4:1.0).
                    interface = Path("/sys/bus/usb/devices") / f"{port}:1.0"
                    interface_id = tuple(
                        (interface / name).read_text().strip().lower()
                        for name in ("bInterfaceClass", "bInterfaceSubClass", "bInterfaceProtocol")
                    )
                    return device_path, interface_id == ("ff", "42", "03")
        except FileNotFoundError:
            pass
        time.sleep(0.05)
    raise TimeoutError(f"no Lapis test device on {port}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="Linux USB path, such as 1-4")
    parser.add_argument("--wait", type=float, default=55, help="seconds to wait for enumeration")
    parser.add_argument("--getvar-product", action="store_true", help="expect OKAYlapis from the getvar probe")
    args = parser.parse_args()
    if not re.fullmatch(r"[0-9]+-[0-9]+(?:\.[0-9]+)*", args.port) or not 0 < args.wait <= 120:
        parser.error("expected a USB port path and a wait between 0 and 120 seconds")

    print(f"Waiting for the Lapis USB test device on {args.port}", flush=True)
    device, fastboot_interface = wait_for_probe(args.port, args.wait)
    getvar = args.getvar_product or fastboot_interface
    payload = b"getvar:product" if getvar else b"Lapis bulk echo\0\xa5\xff"
    expected = b"OKAYlapis" if getvar else payload
    print("Sending getvar:product" if getvar else "Sending bulk echo payload", flush=True)
    send = ctypes.create_string_buffer(payload)
    receive = ctypes.create_string_buffer(512)
    interface = struct.pack("I", 0)
    stage = "open test device"
    fd = None
    try:
        fd = os.open(device, os.O_RDWR)
        stage = "claim interface"
        fcntl.ioctl(fd, usb_ioctl(2, 15, len(interface)), interface)
        stage = "bulk OUT"
        sent = transfer(fd, 0x01, send, len(payload))
        stage = "bulk IN"
        got = transfer(fd, 0x81, receive, len(receive))
    except OSError as error:
        raise RuntimeError(f"{stage}: {error}") from error
    finally:
        if fd is not None:
            os.close(fd)  # usbfs releases interface 0.
    if sent != len(payload) or receive.raw[:got] != expected:
        raise RuntimeError(f"USB reply mismatch: sent {sent}, received {receive.raw[:got]!r}")
    if getvar:
        print(f"USB getvar product verified on {args.port}: lapis")
    else:
        print(f"USB bulk echo verified on {args.port}: {got} bytes matched")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError) as error:
        raise SystemExit(str(error)) from error
