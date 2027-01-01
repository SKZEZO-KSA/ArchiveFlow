#!/usr/bin/env python3
"""Run against the CLI linked with the bundled (patched) libarchive."""
import binascii
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

root = Path(__file__).resolve().parents[1]
cli = Path(sys.argv[1] if len(sys.argv) > 1 else root/'build/archiveflow-vendored').resolve()

def run(*args, ok=True):
    p = subprocess.run([str(cli), *map(str,args)], capture_output=True, text=True, timeout=120)
    assert (p.returncode == 0) == ok, (args, p.stdout, p.stderr)
    return p

def decode(path):
    lines=path.read_bytes().splitlines()
    start=next(i for i,s in enumerate(lines) if s.startswith(b'begin '))+1
    return b''.join(binascii.a2b_uu(s) for s in lines[start:] if s and s!=b'end')

def number(n):
    return b'\xff'+struct.pack('<Q', n)

def sparse_copy(path, size):
    # One Copy-coded regular file, no payload CRC; start/header CRCs are valid.
    header=(b'\x01\x04\x06\x00\x01\x09'+number(size)+b'\x00'
            b'\x07\x0b\x01\x00\x01\x01\x00\x0c'+number(size)+b'\x00'
            b'\x08\x00\x00\x05\x01\x11\x15\x00'+ 'large.bin\0'.encode('utf-16le')+b'\x00\x00')
    start=struct.pack('<QQI',size,len(header),zlib.crc32(header))
    with path.open('wb') as f:
        f.write(b"7z\xbc\xaf\x27\x1c\x00\x04"+struct.pack('<I',zlib.crc32(start))+start)
        f.seek(size+32)
        f.write(header)

with tempfile.TemporaryDirectory(prefix='af-7z-') as temp:
    t=Path(temp)
    fixtures=root/'vendor/libarchive/libarchive/test'
    cases=['copy','copy_2','lzma1','lzma1_2','lzma1_lzma2','lzma2','bzip2','deflate','ppmd',
           'bcj_copy','bcj_lzma1','bcj_lzma2','bcj_bzip2','bcj_deflate',
           'bcj2_copy_1','bcj2_copy_2','bcj2_copy_lzma','bcj2_lzma1_1','bcj2_lzma1_2',
           'bcj2_lzma2_1','bcj2_lzma2_2','bcj2_bzip2','bcj2_deflate',
           'delta_lzma1','delta_lzma2','delta4_lzma1','delta4_lzma2',
           'empty_archive','empty_file','lzma2_arm','lzma2_arm64','lzma2_powerpc','lzma2_sparc']
    for case in cases:
        a=t/(case+'.7z');a.write_bytes(decode(fixtures/f'test_read_format_7zip_{case}.7z.uu'))
        run('test',a)
        run('extract',a,t/(case+'-out'))
    # Fragment every 7 bytes: crosses the signature, packed data and header.
    original=(t/'lzma2.7z').read_bytes()
    for i,off in enumerate(range(0,len(original),7),1):
        (t/f'split.7z.{i:03d}').write_bytes(original[off:off+7])
    run('extract',t/'split.7z.001',t/'split-out')
    def tree(p):return {str(f.relative_to(p)):f.read_bytes() for f in p.rglob('*') if f.is_file()}
    assert tree(t/'split-out') == tree(t/'lzma2-out')
    (t/'split.7z.002').unlink()
    run('test',t/'split.7z.001',ok=False)
    bad=t/'bad.7z'; data=bytearray(original);data[8]^=1;bad.write_bytes(data)
    run('test',bad,ok=False)
    for case in ['encryption','encryption_header']:
        a=t/(case+'.7z');a.write_bytes(decode(fixtures/f'test_read_format_7zip_{case}.7z.uu'))
        run('test',a,ok=False)
    # 40 GiB + 31: tiny low 32 bits exposes the header-lookahead comparison.
    huge=t/'huge.7z'; sparse_copy(huge,40*1024**3+31)
    # Optional null-write CLI exercises full extraction without occupying 40 GiB.
    if os.environ.get('AF_LARGE_CLI'):
        saved=cli;cli=Path(os.environ['AF_LARGE_CLI']).resolve()
        p=run('extract',huge,t/'huge-out');cli=saved
        assert 'bytes=42949672991' in p.stdout,p.stdout
    print(f'PASS: {len(cases)} codecs/filters fixtures: integrity + extraction; split volumes; missing part; CRC; encryption rejection; 40 GiB fixture ' + ('extracted with discarded output.' if os.environ.get('AF_LARGE_CLI') else 'generated (large extraction not requested).'))
