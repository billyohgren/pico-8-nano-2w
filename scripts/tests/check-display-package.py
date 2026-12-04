import gzip, hashlib, io, pathlib, stat, sys, zipfile

def entries(raw):
    result = {}
    p = 0
    while True:
        header = raw[p:p+110]
        assert header[:6] in (b'070701',b'070702')
        fields=[int(header[6+i*8:14+i*8],16) for i in range(13)]
        mode,uid,gid,size,rmajor,rminor,namesize=fields[1],fields[2],fields[3],fields[6],fields[9],fields[10],fields[11]
        p+=110
        name=raw[p:p+namesize-1].decode()
        p=(p+namesize+3)&~3
        data=raw[p:p+size]
        p=(p+size+3)&~3
        if name=='TRAILER!!!': break
        result[name.removeprefix('./')]=(mode,uid,gid,rmajor,rminor,data)
    return result

package=pathlib.Path('/src/output/gpicase-display-diagnostic-v4.zip')
with zipfile.ZipFile(package) as z:
    assert set(z.namelist())=={'rootfs.cpio.gz','gpicase.txt','README.txt'}
    active=lambda text: [line for line in text.splitlines() if line and not line.startswith('#')]
    previous=active(pathlib.Path('/src/board/pico8/rpi-zero2w/gpicase.txt').read_text().replace('dtparam=rotate=90','dtparam=rotate=0'))
    candidate=active(z.read('gpicase.txt').decode())
    assert [line for line in candidate if line not in previous]==[]
    assert not [line for line in previous if line not in candidate]
    assert all(len(line)<=98 for line in candidate)
    diagnostic=entries(gzip.decompress(z.read('rootfs.cpio.gz')))
original=entries(gzip.decompress(pathlib.Path('/build/images/rootfs.cpio.gz').read_bytes()))
added=set(diagnostic)-set(original)
assert added=={'usr/sbin/display-report','usr/sbin/display-diagnostic','usr/sbin/display-test'},added
assert not set(original)-set(diagnostic)
for name,entry in original.items():
    if name=='etc/inittab':
        expected=entry[-1].replace(b'::sysinit:/etc/init.d/S25modules start\n',b'::sysinit:/etc/init.d/S25modules start\n::sysinit:/usr/sbin/display-diagnostic\n')
        assert diagnostic[name][:-1]==entry[:-1]
        assert diagnostic[name][-1]==expected
    else:
        assert diagnostic[name]==entry,name
for name in added:
    assert diagnostic[name][0]&0o777==0o755,name
assert stat.S_ISCHR(diagnostic['dev/console'][0])
assert diagnostic['dev/console'][3:5]==(5,1)
assert diagnostic['usr/sbin/display-test'][-1][:5]==b'\x7fELF\x01'
print('PASS: all original file contents, permissions, owners and devices preserved; only diagnostic helpers and sysinit added')
print('PASS: console device preserved; diagnostic ELF is 32-bit and executable')
print('PASS: panel profile is exactly the rotation-disabled baseline')
print('ZIP SHA256:',hashlib.sha256(package.read_bytes()).hexdigest())
