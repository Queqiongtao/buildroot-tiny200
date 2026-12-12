#!/usr/bin/env python3
"""Rebuild WiFi delivery and record exit statuses; run after font generation."""
import pathlib, subprocess, json, hashlib, shutil
root=pathlib.Path(__file__).resolve().parents[3];out=root/'output/wifi-ui';out.mkdir(exist_ok=True)
images=root/'output/images';baseline=root/'output/wifi-ui-baseline'
names=['zImage','devicetree.dtb','u-boot-sunxi-with-spl.bin']
manifest=baseline/'unchanged-images.json'
if not manifest.exists():manifest.write_text(json.dumps({name:hashlib.sha256((images/name).read_bytes()).hexdigest() for name in names},indent=2)+'\n')
results={}
for name,command in [
 ('backend',['python3','package/handheld-ui/tests/run-backend.py']),
 ('ui',['python3','package/handheld-ui/tests/run-ui.py']),
 ('ui-build',['output/host/bin/host-make','handheld-ui-rebuild']),
 ('images',['output/host/bin/host-make'])]:
    if name=='images':
        for pattern in ['rootfs.*','sysimage-*.img']:
            for p in images.glob(pattern):
                if p.is_file() or p.is_symlink():p.unlink()
    print('Running',name,flush=True)
    with (out/(name+'.log')).open('w') as log:
        result=subprocess.run(command,cwd=root,stdout=log,stderr=subprocess.STDOUT)
    results[name]=result.returncode;(out/'build-results.json').write_text(json.dumps(results,indent=2)+'\n')
    result.check_returncode()
shutil.copy2(images/'rootfs.squashfs',out/'rootfs.squashfs')
for p in (root/'output/wifi-ui-tests').glob('*.png'):shutil.copy2(p,out/p.name)
print('Build completed',flush=True)
