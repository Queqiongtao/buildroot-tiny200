#!/usr/bin/env python3
"""Headless host LVGL build. No display device or board access required."""
import pathlib, subprocess, os
root=pathlib.Path(__file__).resolve().parents[3]
out=root/'output/wifi-ui-tests';out.mkdir(exist_ok=True)
src=root/'package/handheld-ui/src';lv=root/'output/build/lvgl-9.6.0'
config=(root/'package/lvgl/lv_conf.h').read_text()
for setting in ['LV_USE_LINUX_DRM','LV_USE_LINUX_FBDEV','LV_USE_EVDEV','LV_USE_LOG']:
    config=config.replace('#define '+setting+' 1','#define '+setting+' 0')
if not (out/'lv_conf.h').exists() or (out/'lv_conf.h').read_text()!=config:
    (out/'lv_conf.h').write_text(config)
subprocess.run(['cmake','-S',str(lv),'-B',str(out/'lvgl'),'-DLV_BUILD_CONF_PATH='+str(out/'lv_conf.h'),'-DCONFIG_LV_BUILD_DEMOS=OFF','-DCONFIG_LV_BUILD_EXAMPLES=OFF','-DLV_FETCH_DEPENDENCIES=OFF','-DBUILD_SHARED_LIBS=OFF','-DCMAKE_BUILD_TYPE=Debug'],check=True)
subprocess.run(['cmake','--build',str(out/'lvgl'),'-j8','--target','lvgl'],check=True)
# Keep actual backend helpers but substitute snapshot/IPC with a deterministic fixture.
flags=['-g','-O1','-ffunction-sections','-fdata-sections','-DLV_CONF_PATH="'+str(out/'lv_conf.h')+'"','-I'+str(src),'-I'+str(lv)]
subprocess.run(['cc',*flags,'-Dwifi_read=real_wifi_read','-Dwifi_send=real_wifi_send','-c',str(src/'wifi.c'),'-o',str(out/'wifi.o')],check=True)
subprocess.run(['cc',*flags,str(pathlib.Path(__file__).with_name('test-ui.c')),str(src/'click-input.c'),str(src/'font_mi_16.c'),str(src/'font_mi_18.c'),str(src/'font_mi_24.c'),str(src/'font_cjk_a.c'),str(src/'font_cjk_b.c'),str(out/'wifi.o'),str(next((out/'lvgl').rglob('liblvgl.a'))),'-Wl,--gc-sections','-lm','-lpthread','-o',str(out/'test-ui')],check=True)
subprocess.run([str(out/'test-ui')],cwd=out,check=True)
# Compile the production config functions with an isolated test path.
subprocess.run(['cc',*flags,'-I'+str(lv/'include'),'-Wno-implicit-function-declaration','-Wno-int-conversion','-Wno-deprecated-declarations',str(pathlib.Path(__file__).with_name('test-sound-config.c')),str(next((out/'lvgl').rglob('liblvgl.a'))),'-Wl,--gc-sections','-lm','-lpthread','-o',str(out/'test-sound-config')],check=True)
subprocess.run([str(out/'test-sound-config')],cwd=out,check=True)
# Exercise the home-screen order parser without linking the app pages.
subprocess.run(['cc',*flags,'-I'+str(lv/'include'),str(pathlib.Path(__file__).with_name('test-app-order.c')),'-o',str(out/'test-app-order')],check=True)
subprocess.run([str(out/'test-app-order')],cwd=out,check=True)
try:
    from PIL import Image
    for f in out.glob('*.ppm'):Image.open(f).save(f.with_suffix('.png'))
except ImportError:pass
