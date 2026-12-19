#!/usr/bin/env python3
"""Stage 2 (macOS): on the fresh 054c:0336 service-mode device, authenticate via libusb.

Key detail: construct SonySenserAuthDevice BEFORE claiming interface 0. UsbDevice.__init__
calls reset(), and on Darwin is_kernel_driver_active() returns true once our own user client
is attached; the failed detach attempt then raises LIBUSB_ERROR_ACCESS.
"""
import os, sys, time, traceback
SDK = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(SDK, "tools", "vendor"))
import usb.util
from pmca.commands.usb import importDriver, getDevice
from pmca.usb.sony import SonySenserAuthDevice, SonySenserCamera

def main():
    drv = importDriver("libusb")
    with drv:
        d = getDevice(drv)
        if d is None:
            print("no camera"); return 1
        print("device:", type(d).__name__)
        a = SonySenserAuthDevice(d.driver)          # must be BEFORE claim
        dev = d.driver.backend.dev
        usb.util.claim_interface(dev, 0)
        print("interface claimed")
        a.start()
        a.authenticate()
        print("AUTH OK on service device")
        cam = SonySenserCamera(d)
        cam.setTerminalEnable(True)
        print("terminal enabled")
        time.sleep(0.5)
        h = cam.readHasp()
        print("readHasp:", (h[:24].hex() if h else None))
    return 0

if __name__ == "__main__":
    sys.exit(main())
