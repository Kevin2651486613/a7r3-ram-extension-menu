// A7R3 macOS native senser-mode switch (prototype v2).
//
// IOKit IOUSBLib capture + mass-storage INQUIRY + Sony StartSenser.
//
// Build:
//   clang -O2 -Wall -isysroot $(xcrun --show-sdk-path) -o switch_senser switch_senser.c \
//         -framework IOKit -framework CoreFoundation
// Run:
//   sudo ./switch_senser --dry
//   sudo ./switch_senser

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/usb/IOUSBLib.h>
#include <IOKit/usb/IOUSBHostFamilyDefinitions.h>
#include <CommonCrypto/CommonDigest.h>

#define CAPTURE_DEVICE_MASK 0x40000000u

static int get_int_prop(io_service_t service, const char *key, int *out)
{
    CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
    if (!k) return 0;
    CFTypeRef v = IORegistryEntryCreateCFProperty(service, k, kCFAllocatorDefault, 0);
    CFRelease(k);
    if (!v) return 0;
    int ok = 0;
    if (CFGetTypeID(v) == CFNumberGetTypeID()) {
        int32_t n = 0;
        if (CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &n)) { *out = n; ok = 1; }
    }
    CFRelease(v);
    return ok;
}

static io_service_t find_camera(int *pid_out)
{
    CFMutableDictionaryRef match = IOServiceMatching("IOUSBHostDevice");
    if (!match) return 0;
    io_iterator_t iter = 0;
    if (IOServiceGetMatchingServices(kIOMainPortDefault, match, &iter) != KERN_SUCCESS) return 0;
    io_service_t found = 0, s;
    while ((s = IOIteratorNext(iter))) {
        int vid = 0, pid = 0;
        if (get_int_prop(s, "idVendor", &vid) && get_int_prop(s, "idProduct", &pid)
            && vid == 0x054c && (pid == 0x0bff || pid == 0x0336 || pid == 0x02a9)) {
            found = s;
            if (pid_out) *pid_out = pid;
            break;
        }
        IOObjectRelease(s);
    }
    IOObjectRelease(iter);
    return found;
}

static const char *ret_name(IOReturn r)
{
    switch ((uint32_t)r) {
    case 0: return "ok";
    case 0xe00002c5: return "exclusive access";
    case 0xe00002c0: return "no device";
    case 0xe00002cd: return "not open";
    case 0xe00002e2: return "not permitted";
    case 0xe000404f: return "pipe stalled";
    case 0xe0005000: return "host pipe stalled";
    default: return "other";
    }
}

static IOUSBDeviceInterface650 **open_device_interface(io_service_t service)
{
    IOCFPlugInInterface **plugin = NULL;
    SInt32 score = 0;
    if (IOCreatePlugInInterfaceForService(service, kIOUSBDeviceUserClientTypeID,
                                          kIOCFPlugInInterfaceID, &plugin, &score) != KERN_SUCCESS
        || !plugin)
        return NULL;
    IOUSBDeviceInterface650 **dev = NULL;
    HRESULT hr = (*plugin)->QueryInterface(plugin, CFUUIDGetUUIDBytes(kIOUSBDeviceInterfaceID650),
                                           (LPVOID *)&dev);
    (*plugin)->Release(plugin);
    return (hr == S_OK) ? dev : NULL;
}

static IOUSBInterfaceInterface700 **open_interface(IOUSBDeviceInterface650 **dev, int number)
{
    IOUSBFindInterfaceRequest req;
    req.bInterfaceClass = kIOUSBFindInterfaceDontCare;
    req.bInterfaceSubClass = kIOUSBFindInterfaceDontCare;
    req.bInterfaceProtocol = kIOUSBFindInterfaceDontCare;
    req.bAlternateSetting = kIOUSBFindInterfaceDontCare;

    io_iterator_t iter = 0;
    if ((*dev)->CreateInterfaceIterator(dev, &req, &iter) != kIOReturnSuccess) return NULL;

    io_service_t service = 0, s;
    while ((s = IOIteratorNext(iter))) {
        int num = -1;
        get_int_prop(s, "bInterfaceNumber", &num);
        if (num == number) { service = s; break; }
        IOObjectRelease(s);
    }
    IOObjectRelease(iter);
    if (!service) return NULL;

    IOCFPlugInInterface **plugin = NULL;
    SInt32 score = 0;
    if (IOCreatePlugInInterfaceForService(service, kIOUSBInterfaceUserClientTypeID,
                                          kIOCFPlugInInterfaceID, &plugin, &score) != KERN_SUCCESS
        || !plugin) {
        IOObjectRelease(service);
        return NULL;
    }
    IOObjectRelease(service);

    IOUSBInterfaceInterface700 **intf = NULL;
    HRESULT hr = (*plugin)->QueryInterface(plugin, CFUUIDGetUUIDBytes(kIOUSBInterfaceInterfaceID700),
                                           (LPVOID *)&intf);
    (*plugin)->Release(plugin);
    return (hr == S_OK) ? intf : NULL;
}

// Bulk-Only INQUIRY: primes the camera after the capture reset (the fork's
// prepare_msc does exactly this on macOS; a BOT reset left it unresponsive).
static int msc_inquiry(IOUSBInterfaceInterface700 **intf, UInt8 pipe_out, UInt8 pipe_in)
{
    unsigned char cbw[31];
    memset(cbw, 0, sizeof(cbw));
    cbw[0] = 0x55; cbw[1] = 0x53; cbw[2] = 0x42; cbw[3] = 0x43; // USBC
    cbw[4] = 0x78; cbw[5] = 0x56; cbw[6] = 0x34; cbw[7] = 0x12; // tag
    cbw[8] = 36; cbw[9] = 0; cbw[10] = 0; cbw[11] = 0;           // transfer length
    cbw[12] = 0x80;                                              // IN
    cbw[13] = 0;                                                 // lun
    cbw[14] = 6;                                                 // CDB length
    cbw[15] = 0x12; cbw[16] = 0; cbw[17] = 0; cbw[18] = 0;
    cbw[19] = 36; cbw[20] = 0;

    IOReturn r = (*intf)->WritePipeTO(intf, pipe_out, cbw, sizeof(cbw), 5000, 5000);
    printf("inquiry cbw 0x%x (%s)\n", r, ret_name(r));
    if (r != kIOReturnSuccess) {
        (*intf)->ClearPipeStallBothEnds(intf, pipe_out);
    }

    unsigned char data[36];
    memset(data, 0, sizeof(data));
    UInt32 data_len = sizeof(data);
    r = (*intf)->ReadPipeTO(intf, pipe_in, data, &data_len, 5000, 5000);
    printf("inquiry data 0x%x (%s)\n", r, ret_name(r));
    if (r != kIOReturnSuccess) {
        (*intf)->ClearPipeStallBothEnds(intf, pipe_in);
        return -1;
    }

    unsigned char csw[13];
    memset(csw, 0, sizeof(csw));
    UInt32 csw_len = sizeof(csw);
    r = (*intf)->ReadPipeTO(intf, pipe_in, csw, &csw_len, 5000, 5000);
    printf("inquiry csw 0x%x (%s) status=%u\n", r, ret_name(r), csw[12]);
    if (r != kIOReturnSuccess) {
        (*intf)->ClearPipeStallBothEnds(intf, pipe_in);
        return -1;
    }
    return (csw[12] == 0) ? 0 : -2;
}

static int senser_packet(IOUSBInterfaceInterface700 **intf, UInt8 pipe_out, UInt8 pipe_in,
                          unsigned int cmd, const unsigned char *data, int dlen,
                          unsigned char *resp, unsigned int *ret)
{
    unsigned char pkt[516];
    memset(pkt, 0, sizeof(pkt));
    unsigned int c = (~cmd) & 0xffff;
    pkt[0] = (unsigned char)(c >> 8);
    pkt[1] = (unsigned char)(c & 0xff);
    if (data && dlen > 0) memcpy(pkt + 4, data, dlen);
    IOReturn r = (*intf)->WritePipeTO(intf, pipe_out, pkt, sizeof(pkt), 3000, 3000);
    if (r != kIOReturnSuccess) {
        printf("senser write cmd=%u 0x%x (%s)\n", cmd, r, ret_name(r));
        (*intf)->ClearPipeStallBothEnds(intf, pipe_out);
        return -1;
    }
    UInt32 rl = 516;
    r = (*intf)->ReadPipeTO(intf, pipe_in, resp, &rl, 3000, 3000);
    if (r != kIOReturnSuccess || rl < 4) {
        printf("senser read cmd=%u 0x%x (%s) len=%u\n", cmd, r, ret_name(r), rl);
        (*intf)->ClearPipeStallBothEnds(intf, pipe_in);
        return -1;
    }
    unsigned int rc = ((unsigned int)resp[0] << 8) | resp[1];
    unsigned int salt = ((unsigned int)resp[2] << 8) | resp[3];
    *ret = ((~rc) & 0xffff) - salt;
    return 0;
}

int main(int argc, char **argv)
{
    int dry = (argc > 1 && strcmp(argv[1], "--dry") == 0);
    int pid = 0;
    io_service_t service = find_camera(&pid);
    if (!service) {
        fprintf(stderr, "NO_CAMERA: no 054c:0bff / 0336 / 02a9 IOUSBHostDevice\n");
        return 2;
    }
    printf("FOUND 054c:%04x\n", pid);
    if (pid == 0x0336 || pid == 0x02a9) {
        printf("ALREADY_SERVICE\n");
        IOObjectRelease(service);
        return 0;
    }
    if (dry) { IOObjectRelease(service); printf("DRY_OK\n"); return 0; }

    IOUSBDeviceInterface650 **dev = open_device_interface(service);
    IOObjectRelease(service);
    if (!dev) { fprintf(stderr, "device interface failed\n"); return 3; }

    IOReturn r = (*dev)->USBDeviceOpenSeize(dev);
    printf("open_seize 0x%x (%s)\n", r, ret_name(r));

    r = (*dev)->USBDeviceReEnumerate(dev, CAPTURE_DEVICE_MASK);
    printf("capture 0x%x (%s)\n", r, ret_name(r));
    if (r != kIOReturnSuccess) {
        if (r == (IOReturn)0xe00002e2) fprintf(stderr, "capture refused: run as root (sudo)\n");
        (*dev)->USBDeviceClose(dev);
        (*dev)->Release(dev);
        return 4;
    }
    (*dev)->USBDeviceClose(dev);
    r = (*dev)->USBDeviceOpenSeize(dev);
    printf("reopen 0x%x (%s)\n", r, ret_name(r));

    // The capture republishes the interface the kernel driver was torn off.
    IOUSBInterfaceInterface700 **intf = NULL;
    for (int i = 0; i < 20 && !intf; i++) {
        intf = open_interface(dev, 0);
        if (!intf) usleep(100 * 1000);
    }
    if (!intf) {
        fprintf(stderr, "interface 0 not found\n");
        (*dev)->USBDeviceReEnumerate(dev, 0);
        (*dev)->USBDeviceClose(dev);
        (*dev)->Release(dev);
        return 5;
    }
    r = (*intf)->USBInterfaceOpen(intf);
    printf("interface_open 0x%x (%s)\n", r, ret_name(r));
    if (r != kIOReturnSuccess) {
        (*intf)->Release(intf);
        (*dev)->USBDeviceReEnumerate(dev, 0);
        (*dev)->USBDeviceClose(dev);
        (*dev)->Release(dev);
        return 6;
    }

    UInt8 n = 0;
    UInt8 pipe_out = 0, pipe_in = 0;
    if ((*intf)->GetNumEndpoints(intf, &n) == kIOReturnSuccess) {
        printf("endpoints %u\n", n);
        for (UInt8 p = 1; p <= n; p++) {
            UInt8 dir = 0, num = 0, type = 0, interval = 0;
            UInt16 maxpkt = 0;
            if ((*intf)->GetPipeProperties(intf, p, &dir, &num, &type, &maxpkt, &interval)
                != kIOReturnSuccess)
                continue;
            UInt8 addr = (UInt8)((dir == kUSBIn ? 0x80 : 0x00) | num);
            printf("  pipe %u dir=%u num=%u type=%u addr=0x%02x\n", p, dir, num, type, addr);
            if (addr == 0x81) pipe_in = p;
            if (addr == 0x02) pipe_out = p;
        }
    }
    if (!pipe_in || !pipe_out) {
        fprintf(stderr, "bulk pipes not found\n");
        (*intf)->USBInterfaceClose(intf);
        (*intf)->Release(intf);
        (*dev)->USBDeviceReEnumerate(dev, 0);
        (*dev)->USBDeviceClose(dev);
        (*dev)->Release(dev);
        return 7;
    }

    int q = msc_inquiry(intf, pipe_out, pipe_in);
    printf("prepare_msc %d\n", q);

    IOUSBDevRequestTO req;
    memset(&req, 0, sizeof(req));
    req.bmRequestType = 0x43;
    req.bRequest = 1;
    req.wValue = 0x37ff;
    req.wIndex = 0xd7aa;
    req.wLength = 0;
    req.pData = NULL;
    req.noDataTimeout = 5000;
    req.completionTimeout = 5000;

    r = (*dev)->DeviceRequestTO(dev, &req);
    printf("start_senser 0x%x (%s)\n", r, ret_name(r));
    printf("NOTE: stall/disconnect here means the camera is switching\n");

    // The vendor STALL is expected: the camera has switched its bulk channel
    // to the Senser protocol. Authenticate in place (pmca's MSC path: PID is
    // still 0bff, so only the first 4 response bytes enter the hash).
    unsigned char resp[516];
    unsigned int ret = 0;
    int auth_ok = 0;
    for (int round = 0; round < 3; round++) {
        memset(resp, 0, sizeof(resp));
        if (senser_packet(intf, pipe_out, pipe_in, 1, NULL, 0, resp, &ret) != 0) break;
        printf("auth round %d cmd1 ret=%u\n", round, ret);
        if (ret != 2 && ret != 8) break;
        unsigned char msg[33];
        msg[0] = 1;
        CC_SHA256(resp + 4, 4, msg + 1);
        memset(resp, 0, sizeof(resp));
        if (senser_packet(intf, pipe_out, pipe_in, 3, msg, sizeof(msg), resp, &ret) != 0) break;
        printf("auth round %d cmd3 ret=%u\n", round, ret);
        if (ret != 4) break;
        if (round == 2) auth_ok = 1;
    }
    if (auth_ok) {
        memset(resp, 0, sizeof(resp));
        if (senser_packet(intf, pipe_out, pipe_in, 5, NULL, 0, resp, &ret) == 0) {
            printf("auth cmd5 ret=%u first=%u\n", ret, resp[4]);
            auth_ok = (ret == 6 && resp[4] == 1);
        } else auth_ok = 0;
    }
    printf("AUTH_%s\n", auth_ok ? "OK" : "FAIL");

    // Keep the capture while the camera re-enumerates; releasing too early can
    // reset it back to mass storage. Poll the registry for service mode.
    int switched = 0;
    for (int i = 0; i < 30; i++) {
        usleep(500 * 1000);
        int p = 0;
        io_service_t s = find_camera(&p);
        if (!s) {
            printf("poll %d: no camera\n", i);
            continue;
        }
        printf("poll %d: mode 054c:%04x\n", i, p);
        IOObjectRelease(s);
        if (p == 0x0336 || p == 0x02a9) { switched = 1; break; }
    }

    if (!switched) {
        (*intf)->USBInterfaceClose(intf);
        (*intf)->Release(intf);
        r = (*dev)->USBDeviceReEnumerate(dev, 0);
        printf("release 0x%x (%s)\n", r, ret_name(r));
        (*dev)->USBDeviceClose(dev);
        (*dev)->Release(dev);
    }
    printf(switched ? "SERVICE_MODE_OK\n" : "STILL_MASS_STORAGE\n");
    return switched ? 0 : 8;
}
