#!/usr/bin/env python3
"""PC-side PTP client, throughput benchmark, DDR1 PULL_PA, burst slot tracker, and .ARW/.DNG exporter."""
import argparse
import array
from pathlib import Path
import struct
import sys
import time

import usb.core
import usb.util

VID = 0x054C
PID_REMOTE = 0x0C33

PTP_TYPE_CMD = 1
PTP_TYPE_DATA = 2
PTP_TYPE_RESP = 3

PTP_RESP_OK = 0x2001

OP_OPEN_SESSION = 0x1002
OP_CLOSE_SESSION = 0x1003
OP_GET_OBJECT_INFO = 0x1008
OP_GET_OBJECT = 0x1009
OP_SDIO_CONNECT = 0x9201
OP_SDIO_GET_EXT_DEV_INFO = 0x9202
OP_SDIO_GET_ALL_EXT_PROP_INFO = 0x9209
OP_INFO = 0x9F01
OP_BENCH = 0x9F02
OP_PULL_PA = 0x9F03
OP_SLOTS = 0x9F04
OP_FAST_DRAIN = 0x9F05
HANDLE_PENDING_CAPTURE = 0xFFFFC001

DEFAULT_CHUNKS = [65532, 262140, 1048572, 2097148]
BENCH_MAGIC = 0x52423031
CRAW_FRAME_BYTES = 42560000  # 8000 x 5320


def inspect_raw_config(dev):
    hdr = bytes(dev.ctrl_transfer(0x80, 0x06, (0x02 << 8) | 0, 0, 9, timeout=1000))
    wtotal = struct.unpack_from("<H", hdr, 2)[0]
    raw = bytes(dev.ctrl_transfer(0x80, 0x06, (0x02 << 8) | 0, 0, wtotal, timeout=1000))
    print(f"[+] Raw Config Descriptor ({len(raw)} bytes)")
    pos = 0
    cur_ep = None
    while pos + 2 <= len(raw):
        blen = raw[pos]
        btype = raw[pos + 1]
        if blen == 0 or pos + blen > len(raw):
            break
        desc = raw[pos:pos + blen]
        if btype == 0x04 and blen >= 9:
            print(f"    IF {desc[2]} alt={desc[3]} nEP={desc[4]} class={desc[5]:02x}/{desc[6]:02x}/{desc[7]:02x}")
        elif btype == 0x05 and blen >= 7:
            cur_ep = desc[2]
            mps = struct.unpack_from("<H", desc, 4)[0]
            print(f"    EP 0x{cur_ep:02x} attr=0x{desc[3]:02x} mps={mps}")
        elif btype == 0x30 and blen >= 6:
            print(f"      -> SS Companion (EP 0x{cur_ep:02x}): bMaxBurst={desc[2]} ({desc[2] + 1} pkts)")
        pos += blen


def find_camera(pid=PID_REMOTE, timeout_s=20.0):
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout_s:
        dev = usb.core.find(idVendor=VID, idProduct=pid)
        if dev is not None:
            try:
                ac = dev.get_active_configuration()
                if ac is None or ac.bConfigurationValue != 1:
                    dev.set_configuration(1)
            except Exception:
                try:
                    dev.set_configuration(1)
                except Exception:
                    pass
            return dev
        time.sleep(0.2)
    return None


def build_cmd(opcode, tid, params=()):
    clen = 12 + 4 * len(params)
    pkt = bytearray(clen)
    struct.pack_into("<IHHI", pkt, 0, clen, PTP_TYPE_CMD, opcode, tid)
    for i, p in enumerate(params):
        struct.pack_into("<I", pkt, 12 + 4 * i, p & 0xFFFFFFFF)
    return bytes(pkt)


def ptp_sdio_connect(dev, ep_out, ep_in, tid, buf):
    """Complete Sony PC Remote SDIO_Connect handshake so the camera leaves 'Connecting...' and enters shooting mode."""
    def _send(op, params=()):
        nonlocal tid
        dev.write(ep_out, build_cmd(op, tid, params), timeout=2000)
        tid += 1
        while True:
            n = dev.read(ep_in, buf, timeout=3000)
            clen, ctype, code, _ = struct.unpack_from("<IHHI", buf, 0)
            if ctype == PTP_TYPE_RESP:
                return code
            got = n
            while got < clen:
                got += dev.read(ep_in, buf, timeout=3000)

    r1 = _send(OP_SDIO_CONNECT, (1, 0, 0))
    r2 = _send(OP_SDIO_CONNECT, (2, 0, 0))
    r3 = _send(OP_SDIO_GET_EXT_DEV_INFO, (0x012C,))
    r4 = _send(OP_SDIO_CONNECT, (3, 0, 0))
    print(f"[+] SDIO_Connect: p1={r1:#x} p2={r2:#x} ext={r3:#x} p3={r4:#x}")
    return tid


def ptp_info(dev, ep_out, ep_in, tid, buf):
    dev.write(ep_out, build_cmd(OP_INFO, tid), timeout=2000)
    n = dev.read(ep_in, buf, timeout=2000)
    clen, ctype, code, _ = struct.unpack_from("<IHHI", buf, 0)
    if ctype != PTP_TYPE_DATA or n < 36:
        raise RuntimeError(f"INFO unexpected packet: len={n} clen={clen} type={ctype} code={code:#x}")
    magic, dma_size, max_chunk, slots, stride, flags = struct.unpack_from("<6I", buf, 12)
    n2 = dev.read(ep_in, buf, timeout=2000)
    _, _, rcode, _ = struct.unpack_from("<IHHI", buf, 0)
    flag_names = []
    if flags & 1:
        flag_names.append("burst15")
    if flags & 2:
        flag_names.append("dma_buf")
    if flags & 4:
        flag_names.append("a7r3_dma")
    if flags & 8:
        flag_names.append("slot_track")
    if flags & 16:
        flag_names.append("fast_drain")
    print(
        f"[+] INFO: magic={magic:#x} dma={dma_size} max_chunk={max_chunk} "
        f"slots={slots} stride={stride:#x} flags={flags:#x}({','.join(flag_names)}) "
        f"resp={rcode:#x} (len={n2})"
    )
    return dma_size, max_chunk, flags


def ptp_slots(dev, ep_out, ep_in, tid, buf):
    dev.write(ep_out, build_cmd(OP_SLOTS, tid), timeout=2000)
    data = bytearray()
    clen = None
    while True:
        n = dev.read(ep_in, buf, timeout=2000)
        data += buf[:n]
        if clen is None and len(data) >= 12:
            clen, ctype, code, _ = struct.unpack_from("<IHHI", data, 0)
            if ctype != PTP_TYPE_DATA or code != OP_SLOTS:
                raise RuntimeError(f"SLOTS bad header: clen={clen} type={ctype} code={code:#x}")
        if clen is not None and len(data) >= clen:
            break
    n2 = dev.read(ep_in, buf, timeout=2000)
    _, _, rcode, _ = struct.unpack_from("<IHHI", buf, 0)
    if rcode != PTP_RESP_OK:
        raise RuntimeError(f"SLOTS bad resp={rcode:#x} len={n2}")
    payload = bytes(data[12:clen])
    write_seq, armed, last_pa, last_bytes, count = struct.unpack_from("<5I", payload, 0)
    records = []
    for i in range(min(count, 128)):
        seq, pa, bsz, ts_ms = struct.unpack_from("<4I", payload, 20 + i * 16)
        records.append({"seq": seq, "pa": pa, "bytes": bsz, "ts_ms": ts_ms})
    return {
        "write_seq": write_seq,
        "armed": armed,
        "last_pa": last_pa,
        "last_bytes": last_bytes,
        "records": records,
    }


def ptp_bench(dev, ep_out, ep_in, tid, buf, mb, chunk):
    dev.write(ep_out, build_cmd(OP_BENCH, tid, (mb, chunk)), timeout=2000)
    t0 = time.monotonic()
    total_expected = 12 + mb * 1048576
    received = 0
    reads = 0
    bad_magic = 0
    while received < total_expected:
        n = dev.read(ep_in, buf, timeout=5000)
        if n <= 0:
            raise RuntimeError("Empty read during BENCH")
        if reads == 0:
            clen, ctype, code, _ = struct.unpack_from("<IHHI", buf, 0)
            if ctype != PTP_TYPE_DATA or clen != total_expected:
                raise RuntimeError(f"BENCH bad header: clen={clen} type={ctype} code={code:#x}")
            if n >= 16 and struct.unpack_from("<I", buf, 12)[0] != BENCH_MAGIC:
                bad_magic += 1
        received += n
        reads += 1
    dt = time.monotonic() - t0
    n_resp = dev.read(ep_in, buf, timeout=2000)
    _, rtype, rcode, _ = struct.unpack_from("<IHHI", buf, 0)
    if rtype != PTP_TYPE_RESP or rcode != PTP_RESP_OK:
        raise RuntimeError(f"BENCH bad resp: len={n_resp} type={rtype} code={rcode:#x}")
    mbps = (mb * 1048576) / dt / 1e6 if dt > 0 else 0.0
    print(
        f"[+] BENCH {mb} MiB chunk={chunk}: {dt*1000:.1f} ms => {mbps:.2f} MB/s "
        f"(reads={reads} bad_magic={bad_magic})"
    )
    return mbps


def ptp_pull_pa(dev, ep_out, ep_in, tid, buf, pa: int, nbytes: int = CRAW_FRAME_BYTES, chunk: int = 0):
    dev.write(ep_out, build_cmd(OP_PULL_PA, tid, (pa, nbytes, chunk)), timeout=3000)
    t0 = time.monotonic()
    out = None
    out_mv = None
    pos = 0
    payload_len = 0
    clen = None
    reads = 0
    buf_mv = memoryview(buf)
    while True:
        n = dev.read(ep_in, buf, timeout=5000)
        if n <= 0:
            raise RuntimeError("Empty read during PULL_PA")
        if reads == 0:
            if n < 12:
                raise RuntimeError(f"Short initial read during PULL_PA: {n}")
            clen, ctype, code, _ = struct.unpack_from("<IHHI", buf, 0)
            if ctype == PTP_TYPE_RESP:
                raise RuntimeError(f"PULL_PA camera returned error resp={code:#x}")
            if ctype != PTP_TYPE_DATA or code != OP_PULL_PA:
                raise RuntimeError(f"PULL_PA bad header: clen={clen} type={ctype} code={code:#x}")
            payload_len = clen - 12
            out = bytearray(payload_len)
            out_mv = memoryview(out)
            take = min(n - 12, payload_len)
            if take > 0:
                out_mv[0:take] = buf_mv[12:12 + take]
                pos = take
        else:
            take = min(n, payload_len - pos)
            if take > 0:
                out_mv[pos:pos + take] = buf_mv[:take]
                pos += take
        reads += 1
        if pos >= payload_len:
            break
    dt = time.monotonic() - t0
    n_resp = dev.read(ep_in, buf, timeout=3000)
    _, rtype, rcode, _ = struct.unpack_from("<IHHI", buf, 0)
    if rtype != PTP_TYPE_RESP or rcode != PTP_RESP_OK:
        raise RuntimeError(f"PULL_PA bad resp: len={n_resp} type={rtype} code={rcode:#x}")
    payload = bytes(out)
    mbps = len(payload) / dt / 1e6 if dt > 0 else 0.0
    print(
        f"[+] PULL pa={pa:#010x}: {len(payload)} B in {dt*1000:.1f} ms => "
        f"{mbps:.2f} MB/s (reads={reads}, first4={payload[:16].hex()})"
    )
    return payload, mbps


def _read_ptp_payload_and_resp(dev, ep_in, buf, timeout_ms=5000, keep_data=False):
    """Read an optional PTP DATA phase followed by RESP; return (payload_bytes, data_len, resp_code)."""
    n = dev.read(ep_in, buf, timeout=timeout_ms)
    if n < 12:
        raise RuntimeError(f"Short PTP header: {n}")
    clen, ctype, code, _ = struct.unpack_from("<IHHI", buf, 0)
    if ctype == PTP_TYPE_RESP:
        return b"", 0, code
    if ctype != PTP_TYPE_DATA:
        raise RuntimeError(f"Unexpected PTP packet type={ctype} code={code:#x}")
    chunks = [bytes(buf[12:min(n, clen)])] if keep_data else None
    got = n
    while got < clen:
        n = dev.read(ep_in, buf, timeout=timeout_ms)
        if keep_data:
            take = min(n, clen - got)
            if take > 0:
                chunks.append(bytes(buf[:take]))
        got += n
    n_resp = dev.read(ep_in, buf, timeout=timeout_ms)
    if n_resp < 12:
        raise RuntimeError(f"Short PTP resp: {n_resp}")
    _, rtype, rcode, _ = struct.unpack_from("<IHHI", buf, 0)
    if rtype != PTP_TYPE_RESP:
        raise RuntimeError(f"Expected RESP, got type={rtype} code={rcode:#x}")
    payload = b"".join(chunks) if keep_data else b""
    return payload, max(0, clen - 12), rcode


def _has_pending_sdio_object(dev, ep_out, ep_in, tid, buf):
    """Drain EP 0x83 interrupt events (needed by Sony PTP to advance 0xD215) and check 0xD215 & 0x8000."""
    ev_buf = array.array("B", bytes(64))
    for _ in range(16):
        try:
            dev.read(0x83, ev_buf, timeout=5)
        except Exception:
            break

    dev.write(ep_out, build_cmd(OP_SDIO_GET_ALL_EXT_PROP_INFO, tid, (0,)), timeout=2000)
    tid += 1
    payload, _, rcode = _read_ptp_payload_and_resp(dev, ep_in, buf, timeout_ms=3000, keep_data=True)
    if rcode != PTP_RESP_OK or len(payload) < 8:
        return tid, False, None

    # Search for property 0xD215 (ObjectInMemory: u16 code=0xD215, u16 type=0x0004, u8 getset, u8 enabled, u16 def, u16 cur)
    obj_in_mem = None
    pos = payload.find(b"\x15\xd2\x04\x00", 8)
    if pos >= 0 and pos + 10 <= len(payload):
        obj_in_mem = struct.unpack_from("<H", payload, pos + 8)[0]
    return tid, (obj_in_mem is not None and (obj_in_mem & 0x8000) != 0), obj_in_mem


def ptp_set_fast_drain(dev, ep_out, ep_in, tid, buf, enable=True):
    """Enable/disable camera-side zero-USB-data drop for GetObject(0xFFFFC001)."""
    dev.write(ep_out, build_cmd(OP_FAST_DRAIN, tid, (1 if enable else 0,)), timeout=2000)
    tid += 1
    n = dev.read(ep_in, buf, timeout=2000)
    if n >= 12:
        _, _, rcode, _ = struct.unpack_from("<IHHI", buf, 0)
        print(f"[+] FAST_DRAIN enable={int(enable)} resp={rcode:#x}")
    return tid


def ptp_drain_pending(dev, ep_out, ep_in, tid, buf, max_items=16, skip_obj_info=False):
    """Drain queued Sony PC Remote capture objects (0xFFFFC001) only when 0xD215 indicates one exists."""
    drained = 0
    for _ in range(max_items):
        tid, pending, obj_in_mem = _has_pending_sdio_object(dev, ep_out, ep_in, tid, buf)
        if not pending:
            if drained == 0:
                print(f"[*] No pending PTP capture object (0xD215={obj_in_mem}) to drain.")
            break
        if not skip_obj_info:
            dev.write(ep_out, build_cmd(OP_GET_OBJECT_INFO, tid, (HANDLE_PENDING_CAPTURE,)), timeout=2000)
            tid += 1
            _, _, rcode = _read_ptp_payload_and_resp(dev, ep_in, buf, timeout_ms=3000, keep_data=False)
            if rcode != PTP_RESP_OK:
                break
        t0 = time.monotonic()
        dev.write(ep_out, build_cmd(OP_GET_OBJECT, tid, (HANDLE_PENDING_CAPTURE,)), timeout=2000)
        tid += 1
        _, nbytes, rcode2 = _read_ptp_payload_and_resp(dev, ep_in, buf, timeout_ms=10000, keep_data=False)
        dt_ms = (time.monotonic() - t0) * 1000.0
        drained += 1
        print(
            f"[+] Drained pending PTP object {HANDLE_PENDING_CAPTURE:#010x}: "
            f"{nbytes} B in {dt_ms:.1f} ms (resp={rcode2:#x})"
        )
        if rcode2 != PTP_RESP_OK:
            break
    return tid, drained


def save_outputs(payload: bytes, out_bin: Path | None, out_arw: Path | None, out_dng: Path | None, out_preview: Path | None):
    if out_bin is not None:
        out_bin.parent.mkdir(parents=True, exist_ok=True)
        out_bin.write_bytes(payload)
        print(f"    -> saved BIN: {out_bin} ({len(payload)} B)")
    if out_arw is not None or out_dng is not None or out_preview is not None:
        import arw_dng

        if out_arw is not None:
            arw_dng.export_arw(payload, out_arw)
            print(f"    -> saved ARW: {out_arw} ({out_arw.stat().st_size} B)")
        bayer14 = None
        if out_dng is not None:
            _, stats, bayer14 = arw_dng.export_dng(payload, out_dng)
            print(
                f"    -> saved DNG: {out_dng} ({out_dng.stat().st_size} B, "
                f"bad_diff={stats['bad_diff']}, bad_idx={stats['bad_idx']}, "
                f"pmin={stats['pmin_med']:.0f}, pmax={stats['pmax_med']:.0f})"
            )
        if out_preview is not None:
            if bayer14 is None:
                bayer14, stats = arw_dng.decode_arw2(payload)
                print(
                    f"    -> decoded ARW2 (bad_diff={stats['bad_diff']}, bad_idx={stats['bad_idx']})"
                )
            arw_dng.export_preview_png(bayer14, out_preview)
            print(f"    -> saved PNG: {out_preview}")


def main():
    ap = argparse.ArgumentParser(description="Sony A7R3 PC Remote (054C:0C33) PTP client & cRAW offload.")
    ap.add_argument("cmd", nargs="?", default="bench", choices=("bench", "info", "slots", "pull", "watch", "drain"))
    ap.add_argument("arg1", nargs="?", default=None, help="MB for bench, or PA/'latest' for pull")
    ap.add_argument("arg2", nargs="?", default=None, help="Byte count for pull")
    ap.add_argument("--pid", default=f"{PID_REMOTE:#x}")
    ap.add_argument("--mb", type=int, default=64)
    ap.add_argument("--chunk", type=int, default=0)
    ap.add_argument("--out", type=Path, default=None, help="Output raw .bin path")
    ap.add_argument("--arw", type=Path, default=None, help="Output .ARW path")
    ap.add_argument("--dng", type=Path, default=None, help="Output .DNG path")
    ap.add_argument("--preview", type=Path, default=None, help="Output preview .png path")
    ap.add_argument("--out-dir", type=Path, default=Path("burst_out"), help="Output directory for watch mode")
    ap.add_argument("--watch-arw", action="store_true", help="Export .ARW in watch mode")
    ap.add_argument("--watch-dng", action="store_true", help="Export .DNG in watch mode")
    ap.add_argument("--watch-preview", action="store_true", help="Export preview .png in watch mode")
    ap.add_argument("--poll-ms", type=int, default=25)
    ap.add_argument("--max-shots", type=int, default=0, help="Stop watch after N shots (0 = forever)")
    ap.add_argument("--connect", action="store_true", help="Run Sony SDIO_Connect (0x9201) handshake")
    ap.add_argument("--no-connect", action="store_true", help="Skip automatic SDIO_Connect handshake in watch mode")
    ap.add_argument("--drain", action="store_true", help="Drain pending PTP capture objects (0xFFFFC001) to clear busy/writing icon")
    args = ap.parse_args()

    pid = int(args.pid, 0)
    print(f"[*] Waiting for camera {VID:04x}:{pid:04x}...")
    dev = find_camera(pid, 20.0)
    if dev is None:
        print("[!] Camera not found")
        return 1
    print(f"[+] Found bcdUSB=0x{dev.bcdUSB:04x}")
    inspect_raw_config(dev)
    usb.util.claim_interface(dev, 0)
    ep_in = 0x81
    ep_out = 0x02
    buf = array.array("B", bytes(2 * 1024 * 1024 + 4096))
    tid = 1

    try:
        dev.write(ep_out, build_cmd(OP_OPEN_SESSION, tid, (1,)), timeout=2000)
        tid += 1
        n = dev.read(ep_in, buf, timeout=2000)
        if n >= 12:
            _, rt, rc, _ = struct.unpack_from("<IHHI", buf, 0)
            print(f"[+] OpenSession resp: type={rt} code={rc:#x}")

        if args.connect or (args.cmd == "watch" and not args.no_connect):
            tid = ptp_sdio_connect(dev, ep_out, ep_in, tid, buf)

        _, _, flags = ptp_info(dev, ep_out, ep_in, tid, buf)
        tid += 1

        fast_drain = False
        if (args.cmd == "drain" or args.drain) and (flags & 16):
            tid = ptp_set_fast_drain(dev, ep_out, ep_in, tid, buf, True)
        # Note: Sony SDIO requires GetObjectInfo(0xFFFFC001) before GetObject(0xFFFFC001)
        # to advance the 0x8000 bit on 0xD215 reliably.

        if args.cmd == "info":
            if args.drain:
                tid, _ = ptp_drain_pending(dev, ep_out, ep_in, tid, buf, skip_obj_info=fast_drain)
            return 0

        if args.cmd == "drain":
            tid, _ = ptp_drain_pending(dev, ep_out, ep_in, tid, buf, skip_obj_info=fast_drain)
            return 0

        if args.cmd == "bench":
            mb = int(args.arg1, 0) if args.arg1 is not None else args.mb
            for chunk in DEFAULT_CHUNKS:
                ptp_bench(dev, ep_out, ep_in, tid, buf, mb, chunk)
                tid += 1
            return 0

        if args.cmd == "slots":
            st = ptp_slots(dev, ep_out, ep_in, tid, buf)
            tid += 1
            print(
                f"[+] SLOTS: armed={st['armed']} write_seq={st['write_seq']} "
                f"last_pa={st['last_pa']:#010x} last_bytes={st['last_bytes']}"
            )
            for rec in st["records"]:
                print(
                    f"    seq={rec['seq']:3d} pa={rec['pa']:#010x} "
                    f"bytes={rec['bytes']} ts_ms={rec['ts_ms']}"
                )
            return 0

        if args.cmd == "pull":
            pa = 0 if (args.arg1 is None or args.arg1.lower() == "latest") else int(args.arg1, 0)
            nbytes = int(args.arg2, 0) if args.arg2 is not None else CRAW_FRAME_BYTES
            payload, _ = ptp_pull_pa(dev, ep_out, ep_in, tid, buf, pa, nbytes, args.chunk)
            tid += 1
            if args.drain:
                tid, _ = ptp_drain_pending(dev, ep_out, ep_in, tid, buf, skip_obj_info=fast_drain)
            save_outputs(payload, args.out, args.arw, args.dng, args.preview)
            return 0

        if args.cmd == "watch":
            st0 = ptp_slots(dev, ep_out, ep_in, tid, buf)
            tid += 1
            seen_seq = st0["write_seq"]
            pulled = 0
            print(f"[*] Watching burst slots (armed={st0['armed']}, initial write_seq={seen_seq})...")
            args.out_dir.mkdir(parents=True, exist_ok=True)
            while args.max_shots <= 0 or pulled < args.max_shots:
                st = ptp_slots(dev, ep_out, ep_in, tid, buf)
                tid += 1
                if st["write_seq"] > seen_seq:
                    for rec in st["records"]:
                        if rec["seq"] <= seen_seq:
                            continue
                        payload, _ = ptp_pull_pa(
                            dev, ep_out, ep_in, tid, buf, rec["pa"], rec["bytes"], args.chunk
                        )
                        tid += 1
                        stem = args.out_dir / f"shot_{rec['seq']:04d}_{rec['pa']:08x}"
                        save_outputs(
                            payload,
                            stem.with_suffix(".bin"),
                            stem.with_suffix(".arw") if args.watch_arw else None,
                            stem.with_suffix(".dng") if args.watch_dng else None,
                            stem.with_suffix(".png") if args.watch_preview else None,
                        )
                        seen_seq = rec["seq"]
                        pulled += 1
                        if args.drain:
                            tid, _ = ptp_drain_pending(dev, ep_out, ep_in, tid, buf, skip_obj_info=fast_drain)
                        if args.max_shots > 0 and pulled >= args.max_shots:
                            break
                time.sleep(max(1, args.poll_ms) / 1000.0)
            return 0
    finally:
        try:
            dev.write(ep_out, build_cmd(OP_CLOSE_SESSION, tid), timeout=1000)
            dev.read(ep_in, buf, timeout=1000)
        except Exception:
            pass
        try:
            usb.util.release_interface(dev, 0)
        except Exception:
            pass
        try:
            usb.util.dispose_resources(dev)
        except Exception:
            pass
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
