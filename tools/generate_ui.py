from PIL import Image,ImageDraw,ImageFont
from pathlib import Path
import json
import os
root=Path(__file__).resolve().parents[1]
font_path=os.environ.get('AF_UI_FONT','/usr/share/fonts/truetype/msttcorefonts/Arial.ttf')
font=ImageFont.truetype(font_path,23)
small=ImageFont.truetype(font_path,19)
labels=[
 ('ArchiveFlow PS3','ArchiveFlow PS3'),('ZIP64 • 7z • RAR • USB storage','إدارة الأرشيفات والملفات الكبيرة'),
 ('English / العربية','العربية / English'),('Source','المصدر'),('Destination','وجهة الحفظ'),
 ('Internal HDD','القرص الداخلي'),('USB storage','وحدة USB'),('Extract archive','فك الضغط'),
 ('Test archive','فحص الأرشيف'),('Create ZIP64','إنشاء ZIP64'),('Create 7z','إنشاء 7z'),
 ('Create TAR.GZ','إنشاء TAR.GZ'),('Create TAR','إنشاء TAR'),('Ready','جاهز'),
 ('Scanning contents','فحص المحتويات'),('Extracting','جاري فك الضغط'),('Verifying','جاري التحقق'),
 ('Compressing','جاري الضغط'),('Completed','اكتملت العملية'),('Operation failed','تعذّرت العملية'),
 ('Circle: cancel','الدائرة: إلغاء'),('Select: language','Select: تغيير اللغة'),
 ('X: open  |  Triangle: actions','X: فتح  |  المثلث: الخيارات'),('L1 / R1: change panel','L1 / R1: تبديل النافذة'),
 ('Start: exit','Start: خروج'),('Unicode filename','اسم ملف بحروف غير لاتينية'),
 ('Cancelled','تم إلغاء العملية'),
 ('Cut','قص'),('Free space','المساحة الحرة'),
 ('Up / Down: more files','الأعلى / الأسفل: بقية الملفات'),('Developed by SKZEZO','تطوير SKZEZO'),
 ('No items in this folder','لا توجد عناصر في هذا المجلد'),('USB: automatic detection','USB: اكتشاف تلقائي'),
 ('MiB/s','MiB/s'),('ETA','الوقت المتبقي'),('files','ملف'),('Elapsed','الوقت المنقضي'),('Checking free space','التحقق من المساحة الحرة'),('Cancelling','جاري الإلغاء'),('Waiting for storage','انتظار استجابة التخزين'),
 ('Choose extraction folder','اختر مجلد الاستخراج'),
 ('Triangle: choose here','المثلث: اختيار هذا المجلد'),
 ('L1: cancel selection','L1: إلغاء الاختيار'),
 ('X: open | Circle: back','X: فتح | الدائرة: رجوع'),
 ('Square: storage roots','المربع: وحدات التخزين'),
 ('Choose a writable folder','اختر مجلدًا قابلًا للكتابة'),
 ('Circle: back','الدائرة: رجوع'),
 ('X: select | Circle: back','X: اختيار | الدائرة: رجوع'),
 ('Do you want to exit?','هل تريد الخروج؟'),('Yes','نعم'),('No','لا'),
 ('Copy','نسخ'),('Paste','لصق'),('Rename','إعادة تسمية'),('Copying','جاري النسخ'),
 ('New name','الاسم الجديد'),('Clipboard ready','جاهز للصق'),('Nothing copied yet','لم يُنسخ عنصر بعد'),
 ('Invalid name','اسم غير صالح'),('Finishing move','جاري إتمام النقل'),
 ('Format USB','تهيئة USB'),('Choose filesystem','اختر نظام الملفات'),
 ('Formatting deletes all USB contents.','التهيئة تحذف جميع محتويات USB.'),
 ('All partitions will be replaced.','بما فيها جميع الأقسام.'),
 ('Do you agree?','هل أنت موافق؟'),('Formatting USB','جاري تهيئة USB'),
 ('R2: format USB','R2: تهيئة USB'),('Connect only the target USB','صل USB المطلوب فقط'),
 ('Cannot format this USB','تعذّرت تهيئة USB'),('Reconnect USB after formatting','أعد توصيل USB بعد التهيئة'),
 ('No USB found','لم يُعثر على USB'),('Preparing USB formatter','جاري تجهيز التهيئة'),
 ('Do not unplug USB','لا تفصل USB أثناء التهيئة')]
labels.extend([('Paste here?', 'هل تريد اللصق هنا؟'),
 ('Merge folders and replace matching files', 'دمج المجلدات واستبدال الملفات المتطابقة')])
im=Image.new('RGBA',(1024,2048));draw=ImageDraw.Draw(im)
meta=[]
for i,pair in enumerate(labels):
 row=[]
 for lang,txt in enumerate(pair):
  x=lang*512;y=1898 if i==73 else 2016 if i==74 else i*26;box=draw.textbbox((0,0),txt,font=font,direction='rtl' if lang else 'ltr')
  w=box[2]-box[0];assert w<=500,(txt,w)
  assert box[3]-box[1]<=25,(txt,box)
  draw.text((x+4,y+1-box[1]),txt,font=font,fill='white',direction='rtl' if lang else 'ltr')
  row.append((x,y,min(w+8,512),22 if i==73 else 26))
 meta.append(row)
assert len(labels)==75
ybase=1920
for c in range(32,127):
 i=c-32;x=(i%32)*32;y=ybase+(i//32)*32
 # Clip each glyph to its own cell: Arial's negative bearings must not
 # leave fragments in adjacent glyphs (notably i/j and punctuation).
 cell=Image.new('RGBA',(32,32));ImageDraw.Draw(cell).text((2,0),chr(c),font=small,fill='white')
 im.paste(cell,(x,y))
im.save(root/'assets'/'ui-atlas.png')
# Big-endian A,R,G,B bytes for RSX A8R8G8B8 texture on the PPU.
b=bytearray()
for r,g,bl,a in im.getdata():b.extend((a,r,g,bl))
(root/'assets'/'ui-atlas.argb').write_bytes(b)
h=['#ifndef UI_ATLAS_H','#define UI_ATLAS_H','typedef struct {int x,y,w,h;} af_tile;','#define AF_ASCII_Y 1920',f'static const af_tile af_tiles[{len(labels)}][2] = {{']
for row in meta:h.append('{'+','.join('{'+','.join(map(str,t))+'}' for t in row)+'},')
h+=['};','static const float af_ascii_advance[95] = {'+','.join(f'{small.getlength(chr(c)):.4f}f' for c in range(32,127))+'};','#endif'];(root/'ps3'/'ui-atlas.h').write_text('\n'.join(h))
(root/'assets'/'labels.json').write_text(json.dumps(labels,ensure_ascii=False,indent=2))
print(f'Atlas generated; Arabic shaped with RAQM; {len(labels)} labels x 2 languages.')
