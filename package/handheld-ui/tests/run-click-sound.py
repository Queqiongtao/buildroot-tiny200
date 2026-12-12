#!/usr/bin/env python3
import os, pathlib, subprocess, tempfile
root = pathlib.Path(__file__).resolve().parents[3]
src = root / 'package/handheld-ui/src'
with tempfile.TemporaryDirectory(prefix='click-sound-') as temp:
    path = pathlib.Path(temp)
    player = path / 'player'
    player.write_text('#!/bin/sh\nprintf "start\\n" >> "$CLICK_TEST_LOG"\nexec sleep 5\n')
    player.chmod(0o755)
    binary = path / 'test'
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-pthread', '-I'+str(src),
                    '-DCLICK_SOUND_PLAYER="'+str(player)+'"', str(src/'click-sound.c'),
                    str(pathlib.Path(__file__).with_name('test-click-sound.c')), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True, env={**os.environ, 'CLICK_TEST_LOG': str(path/'calls')}, timeout=8)
    player.unlink()
    subprocess.run([str(binary)], check=True, env={**os.environ, 'CLICK_TEST_MISSING': '1'}, timeout=3)
