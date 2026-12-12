#!/usr/bin/env python3
import pathlib, subprocess, tempfile, os
root=pathlib.Path(__file__).resolve().parents[3]
src=root/'package/handheld-ui/src'
with tempfile.TemporaryDirectory(prefix='wifi-tests-') as tmp:
    d=pathlib.Path(tmp)
    for f in ['wifi-manager.c','wifi.h','wifi.c']:
        text=(src/f).read_text().replace('/var/run/',tmp+'/').replace('/etc/',tmp+'/')
        (d/f).write_text(text)
    (d/'wpa_ctrl.h').write_text((root/'output/staging/usr/include/wpa_ctrl.h').read_text())
    text=(pathlib.Path(__file__).with_name('test-backend.c')).read_text().replace('/var/run/',tmp+'/')
    (d/'test.c').write_text(text)
    subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-g','-fsanitize=address,undefined','-I'+str(d),str(d/'test.c'),str(d/'wifi.c'),'-o',str(d/'test')],check=True)
    subprocess.run([str(d/'test')],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
