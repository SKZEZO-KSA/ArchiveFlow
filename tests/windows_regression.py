from pathlib import Path
import subprocess as sp, tempfile,zipfile,uu,os
import sys
exe=Path(sys.argv[1]).resolve()
def run(*a,ok=True):
 r=sp.run([exe,*a],capture_output=True)
 print(a[0],Path(a[1]).name,r.returncode,r.stdout.decode().strip(),r.stderr.decode(errors="replace")[:120])
 assert (r.returncode==0)==ok
with tempfile.TemporaryDirectory(dir='.') as td:
 d=Path(td).resolve()
 def path(p):return (d/p).as_posix()[2:]
 for name in ('src','dst'):
  (d/name).mkdir()
  (d/name/'a').write_text(name)
 (d/'dst/keep').touch()
 run('copy',path('src'),path('dst'),ok=False)
 run('merge',path('src'),path('dst'))
 assert (d/'dst/a').read_text()=='src' and (d/'dst/keep').exists()
 run('merge',path('src'),path('src'),ok=False)
 run('merge-move',path('src'),path('dst'))
 assert not (d/'src').exists()
 with zipfile.ZipFile(d/'t.zip','w',zipfile.ZIP_DEFLATED) as z:z.writestr('dir/file','Hello'*500)
 b=(d/'t.zip').read_bytes()
 for i in range(0,len(b),55):(d/('t.zip.%03d'%(1+i//55))).write_bytes(b[i:i+55])
 for i,n in enumerate(['t.zip','t.zip.001']):
  run('extract',path(n),path(str(i)))
  assert (d/str(i)/'dir/file').read_text()=='Hello'*500
 for name in ['test_read_format_rar5_stored.rar','test_read_format_rar_binary_data.rar','test_read_format_7zip_bcj_lzma2.7z','test_rar_multivolume_single_file.part1.rar','test_read_format_rar5_multiarchive_solid.part01.rar']:
  for f in Path('vendor/libarchive/libarchive/test').glob(name.replace('part1','part*').replace('part01','part*')+'.uu'):
   uu.decode(str(f),str(d/f.stem))
  run('test',path(name))
 m=bytearray(b)
 pos=m.index(b'PK\x01\x02')
 m[pos+42:pos+46]=(2).to_bytes(4,'little')
 (d/'badindex.zip').write_bytes(m)
 run('extract',path('badindex.zip'),path('restored'))
 assert (d/'restored/dir/file').read_text()=='Hello'*500
 m[42]^=1
 (d/'badcrc.zip').write_bytes(m)
 run('test',path('badcrc.zip'),ok=False)
import ctypes,msvcrt
with tempfile.TemporaryDirectory(dir='.') as td:
 d=Path(td).resolve()
 with open(d/'large.zip','w+b') as f:
  ret=ctypes.c_ulong()
  assert ctypes.windll.kernel32.DeviceIoControl(ctypes.c_void_p(msvcrt.get_osfhandle(f.fileno())),0x900c4,None,0,None,0,ctypes.byref(ret),None)
  with zipfile.ZipFile(f,'w') as z:
   z.writestr('first.txt','begin')
   f.seek(50*1024**3)
   z.start_dir=f.tell()
   z.writestr('last.txt','end')
 print('size',(d/'large.zip').stat().st_size)
 run('extract',path('large.zip'),path('out'))
 assert (d/'out/last.txt').read_text()=='end'
