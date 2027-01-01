import zipfile,zlib,ctypes,sys
from pathlib import Path
N=50*1024
b=bytes(1<<20)
lib=ctypes.CDLL('C:/MinGW/bin/zlib1.dll')
combine=lib.crc32_combine
combine.argtypes=[ctypes.c_uint32,ctypes.c_uint32,ctypes.c_long]
combine.restype=ctypes.c_uint32
partcrc=zlib.crc32(b)
c=zlib.compressobj(6,zlib.DEFLATED,-15)
chunk=c.compress(b)+c.flush(zlib.Z_FULL_FLUSH)
end=c.flush(zlib.Z_FINISH)
with zipfile.ZipFile(sys.argv[1],'w',allowZip64=True) as z:
 info=zipfile.ZipInfo('50GiB.bin')
 info.compress_type=8
 info.file_size=N*len(b)
 info.compress_size=N*len(chunk)+len(end)
 info.header_offset=0
 info.CRC=0
 for i in range(N):info.CRC=combine(info.CRC,partcrc,len(b))
 z.fp.write(info.FileHeader(True))
 for i in range(N//1024):z.fp.write(chunk*1024)
 z.fp.write(end)
 z.start_dir=z.fp.tell()
 z.filelist.append(info)
 z.NameToInfo[info.filename]=info
 z.writestr('end.txt','OK')
print(zipfile.ZipFile(sys.argv[1]).infolist())

