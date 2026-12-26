#import <Foundation/Foundation.h>
#import <IOUSBHost/IOUSBHost.h>
#import <IOKit/IOKitLib.h>
#include <dirent.h>
#include <errno.h>
#include <spawn.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/wait.h>
#include <unistd.h>

static void perr(NSString *tag, NSError *e) {
    if (e) printf("%s error: %s\n", tag.UTF8String, e.description.UTF8String);
    fflush(stdout);
}

static int capture_test(void) {
    printf("euid=%d auid check: uid=%d\n", geteuid(), getuid());
    fflush(stdout);
    io_service_t svc = 0;
    for (int i = 0; i < 3 && !svc; i++) {
        NSMutableDictionary *match = (__bridge NSMutableDictionary *)
            [IOUSBHostDevice createMatchingDictionaryWithVendorID:@(0x054c)
                                                        productID:@(0x0bff)
                                                        bcdDevice:nil
                                                      deviceClass:nil
                                                   deviceSubclass:nil
                                                   deviceProtocol:nil
                                                            speed:nil
                                                   productIDArray:nil];
        svc = IOServiceGetMatchingService(kIOMainPortDefault, (__bridge CFDictionaryRef)match);
        if (!svc) sleep(1);
    }
    printf("device service=0x%x\n", svc);
    if (!svc) return 2;
    NSError *err = nil;
    IOUSBHostDevice *dev = [[IOUSBHostDevice alloc] initWithIOService:svc
                                                               options:IOUSBHostObjectInitOptionsDeviceCapture
                                                                 queue:nil
                                                                 error:&err
                                                      interestHandler:nil];
    perr(@"dev init", err);
    if (!dev) { IOObjectRelease(svc); return 3; }
    err = nil;
    BOOL ok = [dev configureWithValue:1 matchInterfaces:NO error:&err];
    printf("configure: %s\n", ok ? "OK" : "FAIL");
    perr(@"configure", err);
    if (!ok) return 4;

    io_iterator_t iter = 0;
    kern_return_t kr = IORegistryEntryGetChildIterator(dev.ioService, kIOServicePlane, &iter);
    printf("child iterator kr=0x%x\n", kr);
    io_object_t child;
    io_service_t ifaceSvc = 0;
    while ((child = IOIteratorNext(iter))) {
        io_name_t name; IOObjectGetClass(child, name);
        printf("  child class=%s\n", name);
        if (strcmp(name, "IOUSBHostInterface") == 0 && !ifaceSvc) {
            ifaceSvc = child;
            continue;
        }
        IOObjectRelease(child);
    }
    IOObjectRelease(iter);
    printf("interface service=0x%x\n", ifaceSvc);
    if (!ifaceSvc) return 5;
    IOUSBHostInterface *intf = nil;
    for (int attempt = 0; attempt < 5 && !intf; attempt++) {
        err = nil;
        intf = [[IOUSBHostInterface alloc] initWithIOService:ifaceSvc
                                                     options:IOUSBHostObjectInitOptionsDeviceCapture
                                                       queue:nil
                                                       error:&err
                                             interestHandler:nil];
        if (!intf) { perr(@"intf init(DeviceCapture)", err); usleep(500000); }
    }
    if (!intf) {
        err = nil;
        intf = [[IOUSBHostInterface alloc] initWithIOService:ifaceSvc
                                                     options:IOUSBHostObjectInitOptionsNone
                                                       queue:nil
                                                       error:&err
                                             interestHandler:nil];
        perr(@"intf init(None)", err);
    }
    if (!intf) return 6;
    const IOUSBInterfaceDescriptor *id = intf.interfaceDescriptor;
    printf("interface %u class=%u subclass=%u proto=%u endpoints=%u\n",
           id->bInterfaceNumber, id->bInterfaceClass, id->bInterfaceSubClass,
           id->bInterfaceProtocol, id->bNumEndpoints);
    err = nil;
    IOUSBHostPipe *epIn = [intf copyPipeWithAddress:0x81 error:&err];
    perr(@"pipe 0x81", err);
    printf("ep 0x81: %s\n", epIn ? "OK" : "FAIL");
    err = nil;
    IOUSBHostPipe *epOut = [intf copyPipeWithAddress:0x02 error:&err];
    perr(@"pipe 0x02", err);
    printf("ep 0x02: %s\n", epOut ? "OK" : "FAIL");

    IOUSBDeviceRequest req = {0x80, 0x06, 0x0100, 0, 18};
    NSMutableData *data = [NSMutableData dataWithLength:18];
    NSUInteger n = 0;
    err = nil;
    ok = [dev sendDeviceRequest:req data:data bytesTransferred:&n completionTimeout:2.0 error:&err];
    printf("GET_DESCRIPTOR: %s transferred=%lu\n", ok ? "OK" : "FAIL", (unsigned long)n);
    perr(@"GET_DESCRIPTOR", err);
    if (n > 0) {
        const uint8_t *b = data.bytes;
        printf("descriptor:");
        for (NSUInteger i = 0; i < n; i++) printf(" %02x", b[i]);
        printf("\n");
    }
    fflush(stdout);
    sleep(1);
    [intf destroy];
    [dev destroy];
    IOObjectRelease(ifaceSvc);
    IOObjectRelease(svc);
    printf("destroyed, restored\n");
    return 0;
}

static int prompt_mode(void) {
    FILE *f = fopen("/tmp/a7r3_tcc_prompt.log", "w");
    if (f) { fprintf(f, "prompt mode start uid=%d euid=%d\n", getuid(), geteuid()); fflush(f); }
    DIR *vols = opendir("/Volumes");
    if (vols) {
        struct dirent *ve;
        while ((ve = readdir(vols))) {
            if (ve->d_name[0] == '.') continue;
            char vpath[PATH_MAX];
            snprintf(vpath, sizeof(vpath), "/Volumes/%s", ve->d_name);
            errno = 0;
            DIR *d = opendir(vpath);
            int e = errno;
            if (f) { fprintf(f, "opendir %s -> %s errno=%d\n", vpath, d ? "OK" : strerror(e), e); fflush(f); }
            if (d) {
                struct dirent *ent;
                int count = 0;
                while ((ent = readdir(d)) && count < 5) { if (f) fprintf(f, "  entry: %s\n", ent->d_name); count++; }
                closedir(d);
            }
        }
        closedir(vols);
    }
    if (f) { fprintf(f, "prompt mode done\n"); fclose(f); }
    return 0;
}

static int spawn_mode(void) {
    pid_t pid;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/tmp/a7r3_capture_spawn.log",
                                     O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0644);
    posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO);
    char *args[] = {"/tmp/a7r3_suid_capture", "capture", NULL};
    char *envp[] = {"PATH=/usr/bin:/bin", NULL};
    int rc = posix_spawn(&pid, args[0], &actions, NULL, args, envp);
    posix_spawn_file_actions_destroy(&actions);
    if (rc != 0) return 10;
    int status = 0; waitpid(pid, &status, 0);
    FILE *f = fopen("/tmp/a7r3_spawn_done.log", "w");
    if (f) { fprintf(f, "spawn rc=%d status=0x%x\n", rc, status); fclose(f); }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 11;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        if (argc > 1 && strcmp(argv[1], "prompt") == 0) return prompt_mode();
        if (argc > 1 && strcmp(argv[1], "spawn") == 0) return spawn_mode();
        return capture_test();
    }
}
