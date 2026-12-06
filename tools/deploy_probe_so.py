#!/usr/bin/env python3
"""Inject a standalone probe .so into im.elf via dlopen (Pure RAM, /tmp_bt). Usage: deploy_probe_so.py <so> [<ko> <modname>]"""
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import deploy_ram as d
from a7r3_addon_console import open_service_session
from ram_loader.build_ram_tools import (
    build_dlopen_stub_bytes,
    build_remote_dlopen_elf,
    build_remote_svc_elf,
)


def main() -> int:
    so_path = Path(sys.argv[1])
    ko_path = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    mod_name = sys.argv[3] if len(sys.argv) > 3 else None
    so_bytes = d.validate_arm32_shared_elf(so_path)
    ctx, backend, sh = open_service_session()
    with ctx:
        sh("echo -n 'keepalive' > /sys/power/wake_lock 2>/dev/null || true")
        d.check_tmpbt_space(sh, len(so_bytes) + 70000)
        if ko_path:
            kb = d.validate_arm32_kmod_elf(ko_path)
            remote_ko = f"/tmp_bt/{ko_path.name}"
            d.upload_tmpbt(backend, sh, remote_ko, kb)
            print(d._run_insmod(sh, remote_ko, mod_name))
        pid = d.get_verified_im_pid(sh)
        maps = sh(f"cat /proc/{pid}/maps")
        libc_base = d.parse_map_rx_base(maps, "/libc-2.11.2.so")
        libdl_base = d.parse_map_rx_base(maps, "/libdl-2.11.2.so")
        reader, writer = "/tmp_bt/sdk_show_hex", "/tmp_bt/sdk_mem_writer"
        d.upload_tmpbt(backend, sh, reader, d.build_show_hex_elf(source_path=f"/proc/{pid}/mem", max_bytes=256), executable=True)
        d.upload_tmpbt(backend, sh, writer, d.build_mem_writer_elf(pid=pid), executable=True)
        svc = libc_base + d.LIBC_SVC_OFF
        target = f"/tmp_bt/{so_path.name}"
        if target in maps:
            raise RuntimeError(f"{target} already mapped; reboot camera first")
        d.upload_tmpbt(backend, sh, target, so_bytes, executable=True)
        mm = build_remote_svc_elf(pid, svc, 192, (0, 0x10000, 7, 0x22, 0xFFFFFFFF, 0))
        d.upload_tmpbt(backend, sh, "/tmp_bt/sdk_mmap", mm, executable=True)
        alloc = d.parse_syscall_result(sh("/tmp_bt/sdk_mmap; echo SVC_RC_$?"))
        try:
            blob, _, res_addr, trap = build_dlopen_stub_bytes(alloc, libdl_base + d.LIBDL_DLOPEN_OFF, libdl_base + d.LIBDL_DLERROR_OFF, target)
            d.upload_tmpbt(backend, sh, "/tmp_bt/sdk_stub.bin", blob)
            if "WR_0" not in sh(f"{writer} 0x{alloc:x} /tmp_bt/sdk_stub.bin; echo WR_$?"):
                raise RuntimeError("mem_writer failed")
            cf = build_remote_svc_elf(pid, svc, 0xF0002, (alloc, alloc + 0x1000, 0))
            d.upload_tmpbt(backend, sh, "/tmp_bt/sdk_cflush", cf, executable=True)
            d.parse_syscall_result(sh("/tmp_bt/sdk_cflush; echo SVC_RC_$?"))
            dl = build_remote_dlopen_elf(pid, alloc, alloc + 0xF800, trap)
            d.upload_tmpbt(backend, sh, "/tmp_bt/sdk_dlopen", dl, executable=True)
            out = sh("/tmp_bt/sdk_dlopen; echo DL_RC_$?", timeout=20)
            if "DL_RC_0" not in out:
                raise RuntimeError(out)
            handle, _ = struct.unpack("<II", d.read_mem_bytes(sh, reader, res_addr, 8))
            print(f"dlopen({target}) -> handle={handle:#x}")
        finally:
            mu = build_remote_svc_elf(pid, svc, 91, (alloc, 0x10000))
            d.upload_tmpbt(backend, sh, "/tmp_bt/sdk_munmap", mu, executable=True)
            d.parse_syscall_result(sh("/tmp_bt/sdk_munmap; echo SVC_RC_$?"))
        time.sleep(1.0)
    return 0


if __name__ == "__main__":
    sys.exit(main())
