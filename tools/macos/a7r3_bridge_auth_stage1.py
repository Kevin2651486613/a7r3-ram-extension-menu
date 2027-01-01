import os, socket, sys, time
import traceback
SDK = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(SDK, "tools", "vendor"))
from pmca.usb.sony import SonySenserAuthDevice
from pmca.usb.driver.generic import GenericUsbException

class Bridge:
    def __init__(self, path="/tmp/a7r3_bridge.sock"):
        self.s = None
        last = None
        for i in range(120):
            if os.path.exists(path):
                try:
                    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                    s.settimeout(30)
                    s.connect(path)
                    self.s = s
                    break
                except OSError as e:
                    last = e
            time.sleep(0.25)
        if self.s is None:
            raise RuntimeError("bridge socket connect failed: %r" % (last,))
        self.f = self.s.makefile("rwb", buffering=0)
    def cmd(self, line):
        self.f.write((line + "\n").encode())
        resp = self.f.readline().decode("utf-8", "replace").strip()
        if resp.startswith("OK"):
            return resp[3:] if resp.startswith("OK ") else ""
        raise RuntimeError("bridge error: %r for cmd %s" % (resp, line[:80]))
    def close(self):
        try: self.cmd("CLOSE")
        except Exception: pass
        try: self.s.close()
        except Exception: pass

class BridgeDriver:
    def __init__(self, br):
        self.br = br
        self.epIn = [0x81]
        self.epOut = [0x02]
    def getId(self):
        return (0x054c, 0x0bff)
    def read(self, length, ep=0, timeout=None):
        data = bytes.fromhex(self.br.cmd("BULKIN %d" % length))
        print("  bulk_in <- %d bytes: %s" % (len(data), data[:16].hex()))
        return data
    def write(self, data, ep=0):
        out = self.br.cmd("BULKOUT " + data.hex())
        print("  bulk_out -> %d bytes: %s" % (len(data), data[:16].hex()))
    def vendorRequestOut(self, request, value, index, data=b""):
        try:
            out = self.br.cmd("CTRL 43 %x %x %x %s" % (request, value, index, data.hex()))
            print("  ctrl_out req=%#x value=%#x index=%#x ok=%s" % (request, value, index, out))
        except Exception as e:
            raise GenericUsbException(str(e))
    def reset(self):
        pass
    def clearHalt(self, ep):
        pass
    def classInterfaceRequestOut(self, request, value, index, data=b""):
        try:
            self.br.cmd("CTRL 21 %x %x %x %s" % (request, value, index, data.hex()))
        except Exception as e:
            raise GenericUsbException(str(e))

def main():
    br = Bridge()
    print("[*] connected to bridge; PING =", br.cmd("PING"))
    drv = BridgeDriver(br)
    auth = SonySenserAuthDevice(drv)
    try:
        print("[*] start()")
        auth.start()
        print("[*] authenticate()")
        auth.authenticate()
        print("[+] AUTH OK")
    except Exception as e:
        print("[!] AUTH FAILED:", repr(e))
        traceback.print_exc()
        br.close()
        return 1
    # wait for camera to re-enumerate as Sony senser device (0x0336 / 0x02a9) via libusb
    import usb.core
    found = None
    for i in range(60):
        for pid in (0x0336, 0x02a9):
            d = usb.core.find(idVendor=0x054c, idProduct=pid)
            if d is not None:
                found = pid
                break
        if found:
            print("[+] camera re-enumerated as 054c:%04x after %.1fs" % (found, i * 0.25))
            break
        time.sleep(0.25)
    if not found:
        print("[!] camera did not appear as senser device yet")
    br.close()
    return 0 if found else 2

if __name__ == "__main__":
    sys.exit(main())
