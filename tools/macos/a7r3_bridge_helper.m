#import <Foundation/Foundation.h>
#import <IOUSBHost/IOUSBHost.h>
#import <IOKit/IOKitLib.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>

static char SOCK_PATH[256] = "/tmp/a7r3_bridge.sock";
static unsigned PRODUCT_ID = 0x0bff;

static void perr(NSString *tag, NSError *e) {
    if (e) printf("%s error: %s\n", tag.UTF8String, e.description.UTF8String);
    fflush(stdout);
}

static int hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static size_t parse_hex(const char *s, uint8_t **out) {
    size_t len = strlen(s);
    if (len % 2) return 0;
    size_t n = len / 2;
    uint8_t *buf = (uint8_t *)malloc(n ? n : 1);
    for (size_t i = 0; i < n; i++) {
        int hi = hexval(s[2*i]), lo = hexval(s[2*i+1]);
        if (hi < 0 || lo < 0) { free(buf); return 0; }
        buf[i] = (uint8_t)((hi << 4) | lo);
    }
    *out = buf;
    return n;
}
static void print_hex(const uint8_t *b, size_t n, FILE *f) {
    static const char *H = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) { fputc(H[b[i] >> 4], f); fputc(H[b[i] & 15], f); }
}

static int find_and_capture(IOUSBHostDevice **outDev, IOUSBHostInterface **outIntf,
                            IOUSBHostPipe **outIn, IOUSBHostPipe **outOut) {
    io_service_t svc = 0;
    for (int i = 0; i < 10 && !svc; i++) {
        NSMutableDictionary *match = (__bridge NSMutableDictionary *)
            [IOUSBHostDevice createMatchingDictionaryWithVendorID:@(0x054c)
                                                        productID:@(PRODUCT_ID)
                                                        bcdDevice:nil
                                                      deviceClass:nil
                                                   deviceSubclass:nil
                                                   deviceProtocol:nil
                                                            speed:nil
                                                   productIDArray:nil];
        svc = IOServiceGetMatchingService(kIOMainPortDefault, (__bridge CFDictionaryRef)match);
        if (!svc) sleep(1);
    }
    if (!svc) { printf("no device service\n"); fflush(stdout); return 2; }
    NSError *err = nil;
    IOUSBHostDevice *dev = [[IOUSBHostDevice alloc] initWithIOService:svc
                                                               options:IOUSBHostObjectInitOptionsDeviceCapture
                                                                 queue:nil
                                                                 error:&err
                                                      interestHandler:nil];
    perr(@"dev init", err);
    if (!dev) { IOObjectRelease(svc); return 3; }
    err = nil;
    if (![dev configureWithValue:1 matchInterfaces:NO error:&err]) {
        perr(@"configure", err); return 4;
    }
    io_iterator_t iter = 0;
    IORegistryEntryGetChildIterator(dev.ioService, kIOServicePlane, &iter);
    io_object_t child; io_service_t ifaceSvc = 0;
    while ((child = IOIteratorNext(iter))) {
        io_name_t name; IOObjectGetClass(child, name);
        if (strcmp(name, "IOUSBHostInterface") == 0 && !ifaceSvc) { ifaceSvc = child; continue; }
        IOObjectRelease(child);
    }
    IOObjectRelease(iter);
    if (!ifaceSvc) { printf("no interface service\n"); fflush(stdout); return 5; }
    IOUSBHostInterface *intf = nil;
    for (int attempt = 0; attempt < 10 && !intf; attempt++) {
        err = nil;
        intf = [[IOUSBHostInterface alloc] initWithIOService:ifaceSvc
                                                     options:IOUSBHostObjectInitOptionsDeviceCapture
                                                       queue:nil
                                                       error:&err
                                             interestHandler:nil];
        if (!intf) { usleep(500000); }
    }
    if (!intf) { perr(@"intf init", err); return 6; }
    err = nil;
    IOUSBHostPipe *epIn = [intf copyPipeWithAddress:0x81 error:&err];
    if (!epIn) { perr(@"pipe 0x81", err); return 7; }
    err = nil;
    IOUSBHostPipe *epOut = [intf copyPipeWithAddress:0x02 error:&err];
    if (!epOut) { perr(@"pipe 0x02", err); return 8; }
    *outDev = dev; *outIntf = intf; *outIn = epIn; *outOut = epOut;
    io_service_t isvc = ifaceSvc; // released later by caller? keep; not critical
    return 0;
}

static void read_config(void) {
    struct stat st;
    /* Config is written by the invoking (unprivileged) user in /tmp; accept it only
       when it is a regular, non-symlink file owned by that user and not writable by others. */
    if (lstat("/tmp/a7r3_bridge_config", &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_uid != getuid() || (st.st_mode & (S_IWGRP | S_IWOTH))) {
        return;
    }
    FILE *cfg = fopen("/tmp/a7r3_bridge_config", "r");
    if (cfg) {
        char buf[256];
        unsigned pid = 0;
        if (fgets(buf, sizeof(buf), cfg)) pid = (unsigned)strtoul(buf, NULL, 0);
        if (pid == 0x0bff || pid == 0x0336 || pid == 0x02a9) PRODUCT_ID = pid;
        if (fgets(buf, sizeof(buf), cfg)) {
            size_t n = strlen(buf);
            while (n && (buf[n-1] == '\n' || buf[n-1] == '\r')) buf[--n] = 0;
            if (n && strncmp(buf, "/tmp/a7r3_bridge", 16) == 0 && n < sizeof(SOCK_PATH)) {
                strncpy(SOCK_PATH, buf, sizeof(SOCK_PATH)-1);
                SOCK_PATH[sizeof(SOCK_PATH)-1] = 0;
            }
        }
        fclose(cfg);
    }
}

static int serve_loop(IOUSBHostDevice *dev, IOUSBHostInterface *intf, IOUSBHostPipe *epIn, IOUSBHostPipe *epOut) {
    unlink(SOCK_PATH);
    int srv = socket(AF_UNIX, SOCK_STREAM, 0);
    if (srv < 0) { perror("socket"); return 20; }
    struct sockaddr_un addr; memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);
    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0) { perror("bind"); return 21; }
    chown(SOCK_PATH, getuid(), getgid());
    chmod(SOCK_PATH, 0600);
    if (listen(srv, 1) < 0) { perror("listen"); return 22; }
    printf("BRIDGE_READY %s\n", SOCK_PATH); fflush(stdout);
    int c = accept(srv, NULL, NULL);
    if (c < 0) { perror("accept"); return 23; }
    close(srv);
    FILE *f = fdopen(c, "r+");
    if (!f) return 24;
    char *line = NULL; size_t cap = 0;
    while (getline(&line, &cap, f) > 0) {
        size_t len = strlen(line);
        while (len && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = 0;
        char *save = NULL;
        char *cmd = strtok_r(line, " ", &save);
        if (!cmd) { fprintf(f, "ERR empty\n"); fflush(f); continue; }
        if (strcmp(cmd, "PING") == 0) {
            fprintf(f, "OK\n"); fflush(f);
        } else if (strcmp(cmd, "CLOSE") == 0) {
            fprintf(f, "OK\n"); fflush(f);
            break;
        } else if (strcmp(cmd, "CTRL") == 0) {
            char *st = strtok_r(NULL, " ", &save);
            char *sr = strtok_r(NULL, " ", &save);
            char *sv = strtok_r(NULL, " ", &save);
            char *si = strtok_r(NULL, " ", &save);
            char *sd = strtok_r(NULL, " ", &save);
            if (!st || !sr || !sv || !si) { fprintf(f, "ERR args\n"); fflush(f); continue; }
            uint8_t *buf = NULL; size_t n = 0;
            if (sd) n = parse_hex(sd, &buf);
            NSError *err = nil; NSUInteger nt = 0;
            IOUSBDeviceRequest req = { (uint8_t)strtoul(st, NULL, 16), (uint8_t)strtoul(sr, NULL, 16),
                                       (uint16_t)strtoul(sv, NULL, 16), (uint16_t)strtoul(si, NULL, 16),
                                       (uint16_t)n };
            NSMutableData *data = n ? [NSMutableData dataWithBytes:buf length:n] : nil;
            BOOL ok = [dev sendDeviceRequest:req data:data bytesTransferred:&nt completionTimeout:5.0 error:&err];
            if (ok) fprintf(f, "OK %lu\n", (unsigned long)nt);
            else fprintf(f, "ERR %ld %s\n", (long)err.code, err.localizedDescription.UTF8String ?: "ctrl");
            fflush(f);
            free(buf);
        } else if (strcmp(cmd, "CTRLIN") == 0) {
            char *st = strtok_r(NULL, " ", &save);
            char *sr = strtok_r(NULL, " ", &save);
            char *sv = strtok_r(NULL, " ", &save);
            char *si = strtok_r(NULL, " ", &save);
            char *sl = strtok_r(NULL, " ", &save);
            if (!st || !sr || !sv || !si || !sl) { fprintf(f, "ERR args\n"); fflush(f); continue; }
            NSUInteger n = strtoul(sl, NULL, 16);
            NSError *err = nil; NSUInteger nt = 0;
            IOUSBDeviceRequest req = { (uint8_t)strtoul(st, NULL, 16), (uint8_t)strtoul(sr, NULL, 16),
                                       (uint16_t)strtoul(sv, NULL, 16), (uint16_t)strtoul(si, NULL, 16),
                                       (uint16_t)n };
            NSMutableData *data = [NSMutableData dataWithLength:n];
            BOOL ok = [dev sendDeviceRequest:req data:data bytesTransferred:&nt completionTimeout:5.0 error:&err];
            if (ok) { fprintf(f, "OK "); print_hex(data.bytes, nt, f); fprintf(f, "\n"); }
            else fprintf(f, "ERR %ld %s\n", (long)err.code, err.localizedDescription.UTF8String ?: "ctrlin");
            fflush(f);
        } else if (strcmp(cmd, "BULKOUT") == 0) {
            char *sd = strtok_r(NULL, " ", &save);
            if (!sd) { fprintf(f, "ERR args\n"); fflush(f); continue; }
            uint8_t *buf = NULL; size_t n = parse_hex(sd, &buf);
            NSError *err = nil; NSUInteger nt = 0;
            NSMutableData *data = [NSMutableData dataWithBytes:buf length:n];
            BOOL ok = [epOut sendIORequestWithData:data bytesTransferred:&nt completionTimeout:5.0 error:&err];
            if (ok) fprintf(f, "OK %lu\n", (unsigned long)nt);
            else fprintf(f, "ERR %ld %s\n", (long)err.code, err.localizedDescription.UTF8String ?: "bulkout");
            fflush(f); free(buf);
        } else if (strcmp(cmd, "BULKIN") == 0) {
            char *sl = strtok_r(NULL, " ", &save);
            if (!sl) { fprintf(f, "ERR args\n"); fflush(f); continue; }
            NSUInteger n = strtoul(sl, NULL, 10);
            if (n == 0 || n > 0x200000) { fprintf(f, "ERR length\n"); fflush(f); continue; }
            NSError *err = nil; NSUInteger nt = 0;
            NSMutableData *data = [NSMutableData dataWithLength:n];
            BOOL ok = [epIn sendIORequestWithData:data bytesTransferred:&nt completionTimeout:5.0 error:&err];
            if (ok) { fprintf(f, "OK "); print_hex(data.bytes, nt, f); fprintf(f, "\n"); }
            else fprintf(f, "ERR %ld %s\n", (long)err.code, err.localizedDescription.UTF8String ?: "bulkin");
            fflush(f);
        } else {
            fprintf(f, "ERR unknown\n"); fflush(f);
        }
    }
    free(line);
    fclose(f);
    return 0;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        umask(077);
        printf("helper start uid=%d euid=%d\n", getuid(), geteuid()); fflush(stdout);
        read_config();
        printf("target pid=0x%x sock=%s\n", PRODUCT_ID, SOCK_PATH); fflush(stdout);
        IOUSBHostDevice *dev = nil; IOUSBHostInterface *intf = nil;
        IOUSBHostPipe *epIn = nil, *epOut = nil;
        int rc = find_and_capture(&dev, &intf, &epIn, &epOut);
        if (rc) { printf("capture failed rc=%d\n", rc); fflush(stdout); return rc; }
        printf("captured; serving bridge\n"); fflush(stdout);
        rc = serve_loop(dev, intf, epIn, epOut);
        printf("bridge ended rc=%d, restoring\n", rc); fflush(stdout);
        [intf destroy];
        [dev destroy];
        unlink(SOCK_PATH);
        printf("restored\n"); fflush(stdout);
        return 0;
    }
}
