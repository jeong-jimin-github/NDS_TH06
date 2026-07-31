"""Print the geometry ranges in an EoSD .std stage file."""

from __future__ import annotations

import struct
import sys

HDR = "<hhiii"  # nbObjects, nbFaces, facesOffset, scriptOffset, unkC
HDR_SIZE = 2 + 2 + 4 + 4 + 4 + 128 + 512 + 512


def main(path: str) -> None:
    b = open(path, "rb").read()
    nobj, nfaces, faces_off, script_off, _ = struct.unpack_from(HDR, b, 0)
    name = b[16:16 + 128].split(b"\0")[0].decode("cp932", "replace")
    song = b[144:144 + 128].split(b"\0")[0].decode("cp932", "replace")
    print(f"{path}: {nobj} objects, {nfaces} faces, stage={name!r} song={song!r}")
    print(f"  facesOffset={faces_off} scriptOffset={script_off} headerSize={HDR_SIZE}")

    offsets = struct.unpack_from(f"<{nobj}I", b, HDR_SIZE)
    quad_count = 0
    for i, off in enumerate(offsets[:4]):
        oid, zlevel, flags = struct.unpack_from("<hbb", b, off)
        px, py, pz, sx, sy, sz = struct.unpack_from("<6f", b, off + 4)
        print(f"  obj{i}: id={oid} z={zlevel} pos=({px:.0f},{py:.0f},{pz:.0f}) "
              f"size=({sx:.0f},{sy:.0f},{sz:.0f})")
        q = off + 28
        while True:
            qtype, bsize, anm, vmidx = struct.unpack_from("<4h", b, q)
            if qtype < 0:
                break
            qx, qy, qz, qw, qh = struct.unpack_from("<5f", b, q + 8)
            if quad_count < 8:
                print(f"      quad type={qtype} anm={anm} pos=({qx:.0f},{qy:.0f},{qz:.0f}) "
                      f"size=({qw:.0f},{qh:.0f})")
            quad_count += 1
            q += bsize

    # instance list
    p = faces_off
    xs, ys, zs, n = [], [], [], 0
    while True:
        iid, unk = struct.unpack_from("<hh", b, p)
        if iid < 0:
            break
        ix, iy, iz = struct.unpack_from("<3f", b, p + 4)
        xs.append(ix)
        ys.append(iy)
        zs.append(iz)
        n += 1
        p += 16
    print(f"  {n} instances  x[{min(xs):.0f},{max(xs):.0f}] "
          f"y[{min(ys):.0f},{max(ys):.0f}] z[{min(zs):.0f},{max(zs):.0f}]")

    # camera script
    p = script_off
    print("  script:")
    for _ in range(20):
        if p + 20 > len(b):
            break
        frame, op, size = struct.unpack_from("<ihh", b, p)
        args = struct.unpack_from("<3f", b, p + 8)
        iargs = struct.unpack_from("<3I", b, p + 8)
        print(f"    f={frame} op={op} size={size} f32={tuple(round(a,1) for a in args)} "
              f"u32={iargs}")
        if frame < 0:
            break
        # The instruction list is a fixed-size array: `size` is the argument size
        # (always 12), the stride is the whole 20-byte record.
        p += 20


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "../nitrofiles/std/stage1.std")
