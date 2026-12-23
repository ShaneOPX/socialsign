import struct,sys
src='/root/.arduino15/packages/esp32/tools/esp32-arduino-libs/idf-release_v5.5-b66b5448-v1/esp32s3/esp_sr/srmodels.bin'
b=open(src,'rb').read()
n=struct.unpack_from('I',b,0)[0]; off=4; models={}
for _ in range(n):
    name=b[off:off+32].rstrip(b'\0').decode(); off+=32
    fc=struct.unpack_from('I',b,off)[0]; off+=4; files={}
    for _ in range(fc):
        fn=b[off:off+32].rstrip(b'\0').decode(); st,ln=struct.unpack_from('II',b,off+32); off+=40
        files[fn]=b[st:st+ln]
    models[name]=files
print({k:{f:len(v) for f,v in d.items()} for k,d in models.items()})
import os
wd='/tmp/espsr/esp-sr/model/wakenet_model/wn9_computer_tts'
new={f:open(os.path.join(wd,f),'rb').read() for f in os.listdir(wd)}
out={}
for k,d in models.items():
    if k.startswith('wn9_'): continue          # drop "Hi ESP"
    out[k]=d
out['wn9_computer_tts_hiesp']=new            # the name carries "hiesp" only so the Arduino library's wake-word filter accepts it
hl=4+len(out)*36+sum(len(d) for d in out.values())*40
hdr=struct.pack('I',len(out)); data=b''
def nm(s): return s.encode().ljust(32,b'\0')
for k,d in out.items():
    hdr+=nm(k)+struct.pack('I',len(d))
    for fn,v in d.items():
        hdr+=nm(fn)+struct.pack('II',hl+len(data),len(v)); data+=v
assert len(hdr)==hl
open('/home/claude/audio/srmodels_computer.bin','wb').write(hdr+data)
print('wrote',len(hdr+data))
