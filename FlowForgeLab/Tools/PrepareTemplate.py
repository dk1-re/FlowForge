r"""Install only required local UE 5.6 template dependencies for the sample host.
Usage: py -3 Tools/PrepareTemplate.py "D:\UE5\UE_5.6"
Does not download anything. No write access to the editor installation is needed.
"""
from __future__ import annotations
import hashlib
from pathlib import Path
import re
import shutil
import sys

START = [
    '/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple',
    '/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Fwd_Right',
    '/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Fwd',
    '/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd',
    '/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle',
    '/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray',
    '/Game/LevelPrototyping/Meshes/SM_Cube',
    '/Game/LevelPrototyping/Meshes/SM_QuarterCylinder',
    '/Game/LevelPrototyping/Meshes/SM_Ramp',
    '/Game/ThirdPerson/MI_ThirdPersonColWay'
]

def main():
    if len(sys.argv) < 2:
        sys.exit('Pass your UE_5.6 installation directory, e.g. py Tools/PrepareTemplate.py "D:/UE5/UE_5.6"')
    ue = Path(sys.argv[1]).resolve()
    templates = ue/'Templates'
    res = templates/'TemplateResources/High'
    target = Path(__file__).resolve().parent.parent
    assert (target/'FlowForgeLab.uproject').is_file()
    files = {}
    def source(name):
        assert re.fullmatch('/Game/[A-Za-z0-9_/]+',name), name
        folder, _, leaf = name[6:].partition('/')
        if not leaf or leaf.startswith('/') or '//' in leaf:
            return None
        for filename in (res/folder/'Content'/(leaf+'.uasset'), templates/'TP_ThirdPerson/Content'/(name[6:]+'.uasset')):
            if filename.is_file():
                return filename
        return None
    def add(name, required=False):
        if name in files:
            return
        src = source(name)
        if not src:
            if required:
                sys.exit('Missing '+name+' in '+str(templates)+'. Install UE 5.6 Templates and Feature Packs.')
            if '--verbose' in sys.argv:print('  optional reference',name)
            return
        dst = target/'Content'/(name[6:]+'.uasset')
        data = src.read_bytes()
        assert dst.resolve().is_relative_to(target/'Content')
        if dst.exists() and dst.read_bytes()!=data:
            sys.exit('Local file differs from the template. Kept intact: '+str(dst))
        files[name] = src,dst,len(data),hashlib.sha256(data).hexdigest()
        # A saved editor asset stores package paths as terminated ANSI strings.
        for ref in sorted(set(re.findall(rb'/Game/[A-Za-z0-9_/]+(?=[\0.:])',data))):
            add(ref.decode('ascii'))
    for name in START: add(name,True)
    for name,(src,dst,size,digest) in sorted(files.items()):
        if '--verbose' in sys.argv: print(f'{size:9d}',name)
        if '--check' not in sys.argv and not dst.is_file():
            dst.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(src,dst)
        if '--check' not in sys.argv:
            assert hashlib.sha256(dst.read_bytes()).hexdigest()==digest
    print('Checked' if '--check' in sys.argv else 'Ready:',len(files),'local assets,',round(sum(info[2] for info in files.values())/2**20,2),'MiB')

if __name__=='__main__': main()
