import socket, json, os, subprocess, sys, hashlib, threading
def dsha(b): return hashlib.sha256(hashlib.sha256(b).digest()).digest()
def rev4(b): return b''.join(b[i:i+4][::-1] for i in range(0,len(b),4))
DIFF = 0.0002
srv = socket.socket(); srv.bind(('127.0.0.1',0)); srv.listen(1); port = srv.getsockname()[1]
p = subprocess.Popen(['./test', str(port), '0.0002'], stdout=subprocess.PIPE, text=True)
c,_ = srv.accept(); f = c.makefile('rw', newline='\n')
en1 = bytes.fromhex('f000000a'); en2size = 4
internal_prev = os.urandom(32)                 # what goes into the header
cb1 = os.urandom(42); cb2 = os.urandom(77)
branches = [os.urandom(32) for _ in range(3)]
ver='20000000'; nbits='1d00ffff'; ntime='6700abcd'
def send(o): f.write(json.dumps(o)+'\n'); f.flush()
def header(en2hex, nonce_hex, ntime_hex):
    cb = cb1+en1+bytes.fromhex(en2hex)+cb2
    root = dsha(cb)
    for b in branches: root = dsha(root+b)
    return (bytes.fromhex(ver)[::-1] + internal_prev + root + bytes.fromhex(ntime_hex)[::-1] + bytes.fromhex(nbits)[::-1] + bytes.fromhex(nonce_hex)[::-1])
ok = bad = 0
for line in f:
    m = json.loads(line)
    if m['method'] == 'mining.subscribe':
        send({'id':m['id'],'result':[[['mining.notify','abc']],en1.hex(),en2size],'error':None})
    elif m['method'] == 'mining.authorize':
        send({'id':m['id'],'result':True,'error':None})
        send({'id':None,'method':'mining.set_difficulty','params':[DIFF]})
        send({'id':None,'method':'mining.notify','params':['job1', rev4(internal_prev).hex(), cb1.hex(), cb2.hex(), [b.hex() for b in branches], ver, nbits, ntime, True]})
    elif m['method'] == 'mining.submit':
        user, job, en2hex, nt, nonce = m['params']
        h = dsha(header(en2hex, nonce, nt))
        target = int(0xFFFF * 2**208 / DIFF)
        good = job=='job1' and int.from_bytes(h,'little') <= target
        ok += good; bad += (not good)
        send({'id':m['id'],'result':bool(good),'error':None if good else [23,'low difficulty',None]})
    elif m['method'] == 'mining.suggest_difficulty':
        pass
out = p.communicate()[0]
print(out); print('pool side: valid=%d invalid=%d' % (ok,bad)); sys.exit(p.returncode)
