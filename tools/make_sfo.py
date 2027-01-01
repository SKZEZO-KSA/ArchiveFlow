"""Deterministic PARAM.SFO writer. Does not generate executable code or PKG."""
import struct,sys,pathlib
fields={'APP_VER':('s','00.34',8),'ATTRIBUTE':('i',0,4),'BOOTABLE':('i',1,4),'CATEGORY':('s','HG',4),'LICENSE':('s','ArchiveFlow PS3 homebrew alpha',512),'PARENTAL_LEVEL':('i',1,4),'PS3_SYSTEM_VER':('s','03.4000',8),'RESOLUTION':('i',63,4),'SOUND_FORMAT':('i',1,4),'TITLE':('s','ArchiveFlow PS3',128),'TITLE_ID':('s','ARCF00001',16),'VERSION':('s','00.34',8)}
keys=bytearray();data=bytearray();entries=[]
for name,(kind,val,maximum) in sorted(fields.items()):
 keyoff=len(keys);keys+=name.encode()+b'\0'
 value=struct.pack('<I',val) if kind=='i' else val.encode()+b'\0'
 assert len(value)<=maximum
 entries.append(struct.pack('<HHIII',keyoff,0x0404 if kind=='i' else 0x0204,len(value),maximum,len(data)))
 data+=value+b'\0'*(maximum-len(value))
key_start=20+16*len(entries);data_start=(key_start+len(keys)+3)&~3
header=struct.pack('<4sIIII',b'\0PSF',0x101,key_start,data_start,len(entries))
pathlib.Path(sys.argv[1]).write_bytes(header+b''.join(entries)+keys+b'\0'*(data_start-key_start-len(keys))+data)
