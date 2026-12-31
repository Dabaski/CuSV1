#!/usr/bin/env python3
"""Bounded every-size / lossless / multi-frame decoder-verified probe.

Not a CTest gate and not a completion claim: this is the reproducible
instrument behind the Checkpoint 1 "bounded size-matrix" evidence in
docs/checkpoint1_evidence_2026-12-29.md.  For every selected (format, shape)
it encodes with av1_gpu_cli, decodes the stream with FFmpeg's libdav1d and
with libaom-av1, and requires decoded raw == encoder recon (plus lossless
recon == source and lossy recon != source).

Formats: 420_8/10/12, mono_8/10/12, 444_8/10/12, 422_8/10/12 (y4m tags
C420[p10|p12], Cmono[10|12], C444[p10|p12], C422[p10|p12]).

Typical invocations (from the repo root, ffmpeg on PATH or --ffmpeg):
  python tools/probe_size_matrix.py --fmts 420_8,444_8,422_8 --maxdim 128
  python tools/probe_size_matrix.py --fmts 420_8,420_10,420_12 --step2 16 \
      --maxdim 128 --frames 2
  python tools/probe_size_matrix.py --fmts 420_8,444_10,422_12 \
      --shapes 64x64,128x128,192x128 --frames 4 --gop 4 --filters
  python tools/probe_size_matrix.py --shapes 8x4096,4096x8,1280x720
  python tools/probe_size_matrix.py --fmts 420_8,444_12 --mindim 136 --maxdim 256 --step 8
  python tools/probe_size_matrix.py --fmts 420_8,444_12 --shapes 128x128,176x144 \
      --filter-set deblock        # deblock | cdef | restoration | full | none
  python tools/probe_size_matrix.py --fmts 420_8,444_8,444_10,422_8,422_10 \
      --shapes 64x64,128x128,192x128,256x256 --frames 4 --gop 4 --filters \
      --pattern checker           # ramp | checker | noise

--mindim bounds the regular grid from below (default: --step); --filter-set
selects a single filter (deblock/cdef/restoration), the full chain, or none
(--filters is an alias for --filter-set full). --pattern selects the
procedural content: ramp (the default ramp/linear pattern), checker (moving
checkerboard of flat tiles plus a linear ramp) or noise (deterministic
multiply-xor hash texture). The default ramp pattern is byte-identical to the
pattern earlier matrices used.

Artifacts are removed for passing cases and kept under --out for failures.
"""

import argparse
import os
import pathlib
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[1]

FMTS = {
    '420_8': ('C420', 'yuv420p', (2, 2), 8),
    '420_10': ('C420p10', 'yuv420p10le', (2, 2), 10),
    '420_12': ('C420p12', 'yuv420p12le', (2, 2), 12),
    'mono_8': ('Cmono', 'gray', None, 8),
    'mono_10': ('Cmono10', 'gray10le', None, 10),
    'mono_12': ('Cmono12', 'gray12le', None, 12),
    '444_8': ('C444', 'yuv444p', (1, 1), 8),
    '444_10': ('C444p10', 'yuv444p10le', (1, 1), 10),
    '444_12': ('C444p12', 'yuv444p12le', (1, 1), 12),
    '422_8': ('C422', 'yuv422p', (2, 1), 8),
    '422_10': ('C422p10', 'yuv422p10le', (2, 1), 10),
    '422_12': ('C422p12', 'yuv422p12le', (2, 1), 12),
}


def make_y4m(w, h, n, path, fmt, pattern='ramp'):
    tag, pix, sub, bd = FMTS[fmt]
    if sub is None:
        planes = [(0, w, h)]
    else:
        sx, sy = sub
        planes = [(0, w, h), (1, w // sx, h // sy), (2, w // sx, h // sy)]
    parts = [('YUV4MPEG2 W%d H%d F30:1 Ip A1:1 %s\n' % (w, h, tag)).encode('ascii')]
    raw = bytearray()
    mask = (1 << bd) - 1
    for f in range(n):
        body = bytearray()
        for p, pw, ph in planes:
            for r in range(ph):
                for c in range(pw):
                    if p == 0:
                        if pattern == 'checker':
                            val = ((c + r + f) & 1) * 64 + ((c * 7 + r * 11 + f * 13) & 63)
                        elif pattern == 'noise':
                            val = ((c * 2654435761) ^ (r * 40503) ^ (f * 97)) & mask
                        else:
                            val = (c * 7 + r * 11 + f * 13 + 64) & mask
                    elif p == 1:
                        if pattern == 'checker':
                            val = ((c + r + f) & 1) * 48 + ((c * 13 + r * 5 + f * 7) & 31) + 20
                        elif pattern == 'noise':
                            val = ((c * 2246822519) ^ (r * 3266489917) ^ (f * 668265263)) & mask
                        else:
                            val = (c * 13 + r * 5 + f * 7 + 200) & mask
                    else:
                        if pattern == 'checker':
                            val = mask - (((c + r + f) & 1) * 48 +
                                          ((c * 13 + r * 5 + f * 7) & 31) + 20)
                        elif pattern == 'noise':
                            val = ((c * 3266489917) ^ (r * 668265263) ^ (f * 2246822519)) & mask
                        else:
                            val = mask - ((c * 13 + r * 5 + f * 7 + 200) & mask)
                    if bd > 8:
                        body.append(val & 0xFF)
                        body.append((val >> 8) & 0xFF)
                    else:
                        body.append(val)
        raw += body
        parts.append(b'FRAME\n' + bytes(body))
    path.write_bytes(b''.join(parts))
    return pix, bytes(raw)


def run(cmd, log):
    p = subprocess.run(cmd, capture_output=True)
    log.write_bytes(p.stdout + p.stderr)
    return p.returncode


def case(out_dir, cli, ffmpeg, fmt, w, h, n, lossless, gop, tiles, filters, qp, tag,
         pattern='ramp'):
    y4m = out_dir / (tag + '.y4m')
    pix, srcraw = make_y4m(w, h, n, y4m, fmt, pattern)
    obu = out_dir / (tag + '.obu')
    rec = out_dir / (tag + '_rec.raw')
    dec = out_dir / (tag + '_dec.raw')
    aom = out_dir / (tag + '_aom.raw')
    args = [str(cli), '-i', str(y4m), '-o', str(obu), '--recon', str(rec)]
    if gop:
        args += ['--gop', gop]
    args += ['--lossless'] if lossless else ['--qp', str(qp)]
    if tiles:
        args += ['--tiles', tiles]
    if filters == 'full':
        args += ['--deblock', '--cdef', '--restoration']
    elif filters == 'deblock':
        args += ['--deblock']
    elif filters == 'cdef':
        args += ['--cdef']
    elif filters == 'restoration':
        args += ['--restoration']
    e0 = run(args, out_dir / (tag + '.log'))
    r0 = a0 = -1
    if e0 == 0:
        r0 = run([str(ffmpeg), '-y', '-i', str(obu), '-f', 'rawvideo', '-pix_fmt', pix,
                  str(dec)], out_dir / (tag + '_dec.log'))
        a0 = run([str(ffmpeg), '-y', '-c:v', 'libaom-av1', '-i', str(obu), '-f',
                  'rawvideo', '-pix_fmt', pix, str(aom)], out_dir / (tag + '_aom.log'))
    rr = rec.read_bytes() if rec.exists() else b''
    dd = dec.read_bytes() if dec.exists() else b''
    aa = aom.read_bytes() if aom.exists() else b''
    raw_ok = (rr == srcraw) if lossless else (rr != srcraw)
    ok = (e0 == 0 and r0 == 0 and a0 == 0 and rr == dd and aa == rr and raw_ok
          and len(rr) == len(srcraw))
    if ok:
        for f in (y4m, obu, rec, dec, aom, out_dir / (tag + '.log'),
                  out_dir / (tag + '_dec.log'), out_dir / (tag + '_aom.log')):
            try:
                f.unlink()
            except OSError:
                pass
    else:
        msg = ''
        if e0 != 0:
            msg = (out_dir / (tag + '.log')).read_text(encoding='utf-8', errors='replace')[-200:]
        elif r0 != 0:
            msg = (out_dir / (tag + '_dec.log')).read_text(encoding='utf-8', errors='replace')[-200:]
        elif a0 != 0:
            msg = (out_dir / (tag + '_aom.log')).read_text(encoding='utf-8', errors='replace')[-200:]
        else:
            msg = 'len=%d/%d dec_eq=%s aom_eq=%s raw_ok=%s' % (
                len(rr), len(srcraw), rr == dd, aa == rr, raw_ok)
        print('FAIL %s %dx%d n=%d %s e0=%d d0=%d a0=%d : %s' % (
            fmt, w, h, n, tag, e0, r0, a0, msg.replace('\n', ' ')))
    return ok


def main():
    default_cli = os.environ.get('CUSV1_CLI', str(ROOT / 'build' / 'tools' / 'cli' / 'Release' / 'av1_gpu_cli.exe'))
    default_ffmpeg = os.environ.get('FFMPEG')
    if not default_ffmpeg:
        bundled = ROOT / 'ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-7.1' / 'bin' / 'ffmpeg.exe'
        default_ffmpeg = str(bundled) if bundled.exists() else 'ffmpeg'
    ap = argparse.ArgumentParser()
    ap.add_argument('--cli', default=default_cli)
    ap.add_argument('--ffmpeg', default=default_ffmpeg)
    ap.add_argument('--out', default=str(ROOT / 'build' / 'n2_ref_probe' / 'size_matrix'))
    ap.add_argument('--fmts', default='420_8')
    ap.add_argument('--maxdim', type=int, default=96)
    ap.add_argument('--mindim', type=int, default=0, help='lower grid bound (default: step)')
    ap.add_argument('--step', type=int, default=8, help='first grid step')
    ap.add_argument('--step2', type=int, default=0, help='if set, second grid step instead')
    ap.add_argument('--shapes', default='', help='comma list of WxH overriding the grid')
    ap.add_argument('--tiles', default='')
    ap.add_argument('--filter-set', default='none', choices=['none', 'deblock', 'cdef', 'restoration', 'full'])
    ap.add_argument('--filters', action='store_true', help='alias for --filter-set full')
    ap.add_argument('--gop', default='')
    ap.add_argument('--frames', type=int, default=1)
    ap.add_argument('--qp', type=int, default=100)
    ap.add_argument('--pattern', default='ramp', choices=['ramp', 'checker', 'noise'])
    args = ap.parse_args()
    out_dir = pathlib.Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    fmts = args.fmts.split(',')
    for f in fmts:
        if f not in FMTS:
            print('unknown format', f)
            return 2
    lo = args.mindim if args.mindim > 0 else args.step
    shapes = [(w, h) for w in range(lo, args.maxdim + 1, args.step)
              for h in range(lo, args.maxdim + 1, args.step)]
    if args.step2:
        lo2 = args.mindim if args.mindim > 0 else args.step2
        shapes = [(w, h) for w in range(lo2, args.maxdim + 1, args.step2)
                  for h in range(lo2, args.maxdim + 1, args.step2)]
    if args.shapes:
        shapes = [(int(a.split('x')[0]), int(a.split('x')[1])) for a in args.shapes.split(',')]
    t0 = time.time()
    total = 0
    failed = 0
    fails = []
    for fmt in fmts:
        for (w, h) in shapes:
            for lossless in (True, False):
                fset = 'full' if args.filters else args.filter_set
                tag = '%s_%dx%d_%s%s' % (fmt, w, h, 'll' if lossless else 'q%d' % args.qp,
                                         ('_' + fset) if fset != 'none' else '')
                if args.pattern != 'ramp':
                    tag += '_' + args.pattern
                ok = case(out_dir, args.cli, args.ffmpeg, fmt, w, h, args.frames, lossless,
                          args.gop, args.tiles or None, fset, args.qp, tag, args.pattern)
                total += 1
                if not ok:
                    failed += 1
                    fails.append(tag)
    dt = time.time() - t0
    print('SUMMARY fmts=%s shapes=%d cases=%d failed=%d elapsed=%.1fs' % (
        ','.join(fmts), len(shapes), total, failed, dt))
    if fails:
        print('FAILED:', ' '.join(fails[:40]))
    print('ALL_OK=%s' % (failed == 0))
    return 0 if failed == 0 else 1


if __name__ == '__main__':
    sys.exit(main())
