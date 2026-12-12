#!/usr/bin/env python3
"""Real wpa_supplicant 2.9 config/control round trip, using its 'none' driver.
Build a host wpa_supplicant/wpa_cli in output/wifi-host-wpa first.
No radio, root privileges, shell password arguments, or network access required.
"""
import pathlib, subprocess, tempfile, time, socket, os
root=pathlib.Path(__file__).resolve().parents[3]
bin=root/'output/wifi-host-wpa/wpa_supplicant'
with tempfile.TemporaryDirectory(prefix='wifi-roundtrip-') as tmp:
    d=pathlib.Path(tmp);conf=d/'wpa.conf'
    conf.write_text(f'ctrl_interface={tmp}\nupdate_config=1\n')
    os.chmod(conf,0o600)
    ssid='中文 AP "\\'.encode()
    password='a"b\\c$`123'
    def start():
        p=subprocess.Popen([str(bin/'wpa_supplicant'),'-Dnone','-i','testwifi','-c',str(conf)],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,umask=0o077)
        for _ in range(100):
            if (d/'testwifi').exists():return p
            if p.poll() is not None:raise RuntimeError('host supplicant did not start')
            time.sleep(.02)
        p.terminate();p.wait();raise RuntimeError('control socket timed out')
    p=start();s=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);s.bind(str(d/'client'));s.settimeout(3)
    def cmd(c):
        s.sendto(c.encode(),str(d/'testwifi'));reply=s.recv(8192).decode();assert not reply.startswith('FAIL'),c.split(' ',1)[0]+' failed';return reply.strip()
    try:
        idx=int(cmd('ADD_NETWORK'));cmd(f'SET_NETWORK {idx} ssid {ssid.hex()}');cmd(f'SET_NETWORK {idx} key_mgmt WPA-PSK');cmd(f'SET_NETWORK {idx} psk "{password}"')
        assert cmd(f'GET_NETWORK {idx} key_mgmt')=='WPA-PSK'
        cmd('SAVE_CONFIG');assert conf.stat().st_mode&0o777==0o600
        assert 'psk="'+password+'"' in conf.read_text()
        assert conf.with_suffix('.conf.tmp').exists() is False
        cmd('TERMINATE');p.wait(timeout=5)
        for _ in range(100):
            if not (d/'testwifi').exists():break
            time.sleep(.01)
        p=start()
        assert cmd(f'GET_NETWORK {idx} key_mgmt')=='WPA-PSK'
        cmd('SAVE_CONFIG');assert 'psk="'+password+'"' in conf.read_text()
        # Supplicant emits non-ASCII SSIDs in hex; require the original raw bytes.
        result=cmd(f'GET_NETWORK {idx} ssid')
        assert result==ssid.hex(),result
        print('real supplicant 2.9: Chinese/space/quote/backslash SSID, literal special password, SAVE_CONFIG mode0600 and restart round trip passed')
    finally:
        s.close();p.terminate();p.wait(timeout=5)
