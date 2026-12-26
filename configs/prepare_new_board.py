"""Local-only preparation for a factory blank board. No serial or network calls."""
import getpass, os, re, struct, subprocess, sys, tempfile, time, warnings
from pathlib import Path

def fields(ssid, password, token, chat, stamp):
    raw = [s.encode('utf-8') for s in (ssid, password, token, chat)]
    for b, cap, minimum in zip(raw, (33,64,128,24), (1,8,8,1)):
        if not minimum <= len(b) < cap or any(c < 32 or c == 127 for c in b):
            raise ValueError()
    if not re.fullmatch(r'[0-9]+:[A-Za-z0-9_-]+', token):
        raise ValueError()
    if not re.fullmatch(r'[1-9][0-9]{0,15}', chat) or int(chat)>4503599627370496:
        raise ValueError()
    if not 1704067200000 <= stamp <= 4102444800000:
        raise ValueError()
    b=bytearray(struct.pack('<II33s64s128s24s7xq',0x4d313743,0,*raw,stamp))
    h=2166136261
    for x in b[8:]:
        h=((h^x)*16777619)&0xffffffff
    struct.pack_into('<I',b,4,h)
    return bytes(b)

def main():
    if len(sys.argv)!=1 or not sys.stdin.isatty():
        sys.exit('Interactive local terminal only. No arguments.')
    warnings.simplefilter('error',getpass.GetPassWarning)
    tool=Path(os.environ['IDF_PATH'])/'components/nvs_flash/nvs_partition_generator/nvs_partition_gen.py'
    folder=Path(os.environ['LOCALAPPDATA']).resolve()/'WearableKWS-Private'
    repo=Path(__file__).resolve().parents[1]
    if not tool.is_file() or not folder.is_dir() or repo in folder.parents or repo==folder:
        sys.exit('Check IDF_PATH and private output directory.')
    target=folder/'m17safe.bin'
    if target.exists():
        sys.exit('Existing image protected. No overwrite.')
    print('M19 Family20: all 20 phrases may notify. Use a private test bot only.')
    if input('Type FAMILY20 to prepare a blank-board configuration: ') != 'FAMILY20':
        sys.exit('Cancelled.')
    answers=[getpass.getpass(label+' (hidden): ') for label in ('SSID','Wi-Fi password','Test bot token','Private chat ID')]
    blob=fields(*answers,int(time.time()*1000))
    if len(blob)!=272 or struct.unpack_from('<I',blob)[0]!=0x4d313743:
        sys.exit('Unexpected configuration layout.')
    with tempfile.TemporaryDirectory(dir=folder) as d:
        tmp=Path(d)
        (tmp/'input.csv').write_text('key,type,encoding,value\nm17cfg_v1,namespace,,\nactive,data,hex2bin,'+blob.hex()+'\n',encoding='ascii')
        subprocess.run([sys.executable,str(tool),'generate','input.csv','out.bin','0x10000'],cwd=d,
                       stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,check=True)
        img=(tmp/'out.bin').read_bytes()
        if len(img)!=65536 or blob not in img or b'm17cfg_v1\0' not in img or b'active\0' not in img:
            raise ValueError()
        with target.open('xb') as f:
            f.write(img)
    print('Local plaintext m17safe.bin prepared. Keep private. No device access.')

if __name__=='__main__':
    try:
        main()
    except (Exception,KeyboardInterrupt):
        sys.exit('Stopped. Check terminal, input sizes, clock, ACL and IDF NVS generator. No automatic retry.')

