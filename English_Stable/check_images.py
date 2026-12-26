"""Inspect only local IDF outputs. No serial access."""
import hashlib,json,struct
from pathlib import Path
def check(ok,what):
    if not ok: raise SystemExit('STOP: '+what)
base=Path(__file__).resolve().parent
build=base/'app/build'
cache=(build/'CMakeCache.txt').read_text(encoding='utf8').splitlines()
flags={s.split(':',1)[0]:s.split('=',1)[1].strip() for s in cache if ':' in s and '=' in s and not s.startswith(('#','//'))}
for key,value in {'M19_DIAG_NO_TELEGRAM':False,'M19_PCM_REPLAY':False,'M19_VAD_SHADOW':True,'M17_RUNTIME_NO_SEED':True}.items():
    check(flags.get(key) in (('ON','1','TRUE') if value else ('OFF','0','FALSE')),key)
check(flags.get('M16_LOCAL_ONLY','0') in ('0','OFF','FALSE'),'M16_LOCAL_ONLY')
check(flags.get('IDF_TARGET')=='esp32s3','target')
args=json.loads((build/'flasher_args.json').read_text())
expected={0:('bootloader/bootloader.bin',0x8000),0x8000:('partition_table/partition-table.bin',4096),
          0x110000:('wkws_m15_mn7_en.bin',0x200000),0x310000:('srmodels/srmodels.bin',0x300000)}
check({int(k,0):v for k,v in args['flash_files'].items()}=={a:v[0] for a,v in expected.items()},'unexpected image map')
for k,v in [('flash_mode','dio'),('flash_size','8MB'),('flash_freq','40m')]:
    check(args['flash_settings'][k]==v,k)
for start,(file,cap) in expected.items():
    data=(build/file).read_bytes()
    check(0<len(data)<=cap,file)
    print(hex(start),file,len(data),hashlib.sha256(data).hexdigest())
    if start==0x110000:
        check(all(k in data for k in (b'I NEED HELP',b'CALL MY FAMILY',b'WK_M19_MODE')), 'not Family20')
    if start==0x8000:
        rows=[]
        for i in range(0,len(data),32):
            magic,t,st,off,size,name,flags=struct.unpack_from('<HBBII16sI',data,i)
            if magic==0xebeb:
                check(hashlib.md5(data[:i]).digest()==data[i+16:i+32],'partition checksum')
                break
            check(magic==0x50aa,'partition magic')
            rows.append((name.rstrip(b'\0').decode(),t,st,off,size,flags))
        else: raise SystemExit('No checksum')
        check(rows==[('nvs',1,2,0x9000,0x6000,0),('phy_init',1,1,0xf000,4096,0),
                     ('m14o_archive',1,64,0x10000,0x100000,0),('mn7_candidate',0,0,0x110000,0x200000,0),
                     ('model',1,130,0x310000,0x300000,0),('m17safe',1,2,0x610000,0x10000,0)],'partition mismatch')
    if start==0x310000:
        check(b'mn7_en' in data and b'mn7_cn' not in data,'expected English model')
        expected_files=json.loads((base/'model_files.json').read_text())
        actual={}
        n,=struct.unpack_from('<I',data)
        check(n==2,'model count')
        pos=4
        spans=[]
        for _ in range(n):
            group,count=struct.unpack_from('<32sI',data,pos)
            pos+=36
            for _ in range(count):
                name,off,size=struct.unpack_from('<32sII',data,pos)
                pos+=40
                key=(group.split(b'\0')[0]+b'/'+name.split(b'\0')[0]).decode()
                check(key not in actual and off+size<=len(data),'index error')
                spans.append((off,size))
                actual[key]=dict(size=size,sha256=hashlib.sha256(data[off:off+size]).hexdigest())
        for off,size in sorted(spans):
            check(off==pos,'pack gap or overlap')
            pos+=size
        check(pos==len(data) and actual==expected_files,'model payload mismatch')
print('Local image layout checked. Device and credentials not verified.')
