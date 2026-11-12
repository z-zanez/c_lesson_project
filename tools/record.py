import os,subprocess,time,json
from pathlib import Path
root=Path(__file__).resolve().parents[1];os.chdir(root)
env=os.environ.copy();env['LD_LIBRARY_PATH']=str(root/'vendor/root/usr/lib/x86_64-linux-gnu')
display=':187';env['DISPLAY']=display
ff=str(next((root/'vendor/python/imageio_ffmpeg/binaries').glob('ffmpeg-*')))
x=None;video=None;terminal=None
try:
    x=subprocess.Popen([str(root/'vendor/root/usr/bin/Xvfb'),display,'-screen','0','1440x1000x24','-nolisten','tcp'],env=env,stdout=subprocess.DEVNULL,stderr=open('recording/xvfb.log','w'))
    time.sleep(2)
    video=subprocess.Popen([ff,'-y','-f','x11grab','-framerate','12','-video_size','1440x1000','-i',display,'-c:v','libx264','-preset','veryfast','-crf','19','-pix_fmt','yuv420p','recording/demo.mp4'],env=env,stdin=subprocess.PIPE,stdout=subprocess.DEVNULL,stderr=open('recording/ffmpeg.log','w'))
    time.sleep(1)
    begun=time.monotonic()
    terminal=subprocess.Popen(['xterm','-geometry','120x44+0+0','-fa','DejaVu Sans Mono','-fs','13','-bg','#181818','-fg','#eeeeee','-xrm','XTerm*selectToClipboard: true','-e','python3','tools/demo.py'],env=env)
    terminal.wait(timeout=280)
    video.communicate(b'q',timeout=30)
    if terminal.returncode!=0:raise RuntimeError('demo terminal failed')
    marks=json.loads(Path('recording/marks.json').read_text())
    for mark in marks:
        subprocess.run([ff,'-y','-ss',str(mark['seconds']+0.7),'-i','recording/demo.mp4','-frames:v','1',f"assets/{mark['name']}.png"],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,check=True)
    print('Recording complete',round(time.monotonic()-begun,1),'seconds')
finally:
    if terminal and terminal.poll() is None:terminal.terminate()
    if video and video.poll() is None:video.terminate()
    if x:x.terminate();x.wait()
