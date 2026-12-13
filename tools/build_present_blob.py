"""Compile/audit the original standalone user-mode presentation function."""
from pathlib import Path
import hashlib,struct,subprocess,os
ROOT=Path(__file__).resolve().parents[1]
def main():
    flags=subprocess.CREATE_NO_WINDOW|subprocess.BELOW_NORMAL_PRIORITY_CLASS if os.name=='nt' else 0
    command='export PATH=/usr/local/pspdev/bin:$PATH; mkdir -p build; psp-gcc -O2 -G0 -mno-abicalls -fno-pic -fno-builtin -fno-stack-protector -Iinclude -c src/present_core.c -o build/present_blob.o && psp-objcopy -O binary --only-section=.text build/present_blob.o build/present_blob.bin'
    subprocess.run(['docker','run','--rm','--entrypoint','sh','--mount',f'type=bind,source={ROOT},target=/work','--workdir','/work','pspdev/pspdev:latest','-lc',command],check=True,creationflags=flags)
    elf=(ROOT/'build/present_blob.o').read_bytes(); shoff=struct.unpack_from('<I',elf,32)[0]; count=struct.unpack_from('<H',elf,48)[0]
    if struct.unpack_from('<I',elf,36)[0]&0xF000!=0x3000:raise ValueError('Presentation trampoline requires the PSP EABI32 calling convention')
    for i in range(count):
        s=struct.unpack_from('<10I',elf,shoff+40*i)
        if s[1] in (4,9) and s[5]:
            target=struct.unpack_from('<10I',elf,shoff+40*s[7])
            if target[2]&2:raise ValueError('Standalone runtime code/data contains relocations/imports')
    raw=(ROOT/'build/present_blob.bin').read_bytes()
    if not 0<len(raw)<=2560 or len(raw)%4:raise ValueError('User code size/alignment invalid')
    words=struct.unpack(f'<{len(raw)//4}I',raw)
    if any(w>>26 in (2,3) for w in words):raise ValueError('User code contains absolute J/JAL')
    sha=hashlib.sha256((ROOT/'src/present_core.c').read_bytes()+(ROOT/'include/present_core.h').read_bytes()).hexdigest()
    text=f'/* Generated from original present_core.c; source SHA256 {sha}. */\nstatic const unsigned int pw_present_blob[]={{\n'
    text+='\n'.join(','.join(f'0x{w:08X}U' for w in words[i:i+8])+',' for i in range(0,len(words),8))+'\n};\n'
    path=ROOT/'include/present_blob.h'
    if not path.exists() or path.read_text()!=text:path.write_text(text)
    print(f'Standalone Allegrex presentation policy: {len(raw)} bytes, no relocations/imports/absolute jumps')
if __name__=='__main__':main()
