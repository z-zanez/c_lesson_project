import os,subprocess,time,json
from pathlib import Path
root=Path(__file__).resolve().parents[1];os.chdir(root)
env=os.environ.copy();env['LD_LIBRARY_PATH']=str(root/'vendor/root/usr/lib/x86_64-linux-gnu');env['DISPLAY']=':188'
ff=str(next((root/'vendor/python/imageio_ffmpeg/binaries').glob('ffmpeg-*')))
xd=str(root/'vendor/root/usr/bin/xdotool')
def run(*args):return subprocess.check_output([xd,*map(str,args)],env=env,text=True).strip()
def click(x,y,wait=1.1):run('mousemove',x,y);run('click',1);time.sleep(wait)
def key(*keys):run('key',*keys);time.sleep(.2)
def type_text(value):run('type','--clearmodifiers',value);time.sleep(.2)
marks=[]
def shot(name):
    subprocess.run([ff,'-y','-f','x11grab','-video_size','1120x820','-i',':188','-frames:v','1',f'assets/gui_{name}.png'],env=env,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,check=True)
    marks.append(name)
def move(x,y,n=9):click(round(110+(x-1)*550/(n-1)),round(125+(n-y)*550/(n-1)))
def confirm():click(330,360)
def load(path):
    click(1010,545);key('ctrl+a');type_text(path);click(640,612,2)
def save(path):
    click(870,545);key('ctrl+a');type_text(path);click(640,612,2)
x=app=video=None
try:
    x=subprocess.Popen([str(root/'vendor/root/usr/bin/Xvfb'),':188','-screen','0','1120x820x24','-nolisten','tcp','-fp',str(root/'vendor/root/usr/share/fonts/X11/misc')],env=env,stdout=subprocess.DEVNULL,stderr=open('recording/gui_xvfb.log','w'));time.sleep(2)
    app=subprocess.Popen(['./arena_gui'],env=env,stdout=open('recording/gui.log','w'),stderr=subprocess.STDOUT);time.sleep(2)
    wid=run('search','--name','Board Arena').splitlines()[0];run('windowfocus',wid)
    video=subprocess.Popen([ff,'-y','-f','x11grab','-framerate','12','-video_size','1120x820','-i',':188','-c:v','libx264','-preset','veryfast','-crf','18','-pix_fmt','yuv420p','recording/gui_demo.mp4'],env=env,stdin=subprocess.PIPE,stdout=subprocess.DEVNULL,stderr=open('recording/gui_ffmpeg.log','w'));time.sleep(1)
    shot('01_ready');click(900,285);move(1,1);move(1,1);shot('02_invalid')
    for pt in [(1,2),(2,1),(2,2),(3,1),(3,2),(4,1),(4,2),(5,1)]:move(*pt)
    shot('03_win');click(870,450);save('saves/gui_gomoku.save');shot('04_saved')
    click(870,497);confirm();load('saves/gui_gomoku.save');shot('05_loaded')
    click(900,592);shot('06_hide');click(900,592)
    click(1010,497);confirm();click(1010,150);click(900,285)
    move(1,2);move(1,1);move(2,1);shot('07_capture');move(1,1);shot('08_suicide')
    click(1010,450);click(1010,450);shot('09_score')
    load('saves/go_ko.save');move(3,3,8);shot('10_ko')
    load('saves/corrupt.save');shot('11_bad_load');click(775,612)
    load('saves/draw.save');shot('12_draw');click(870,450);shot('13_undo')
    click(1010,497);confirm();click(870,150)
    for _ in range(10):click(1045,235,.15)
    click(900,285);move(19,19,19);shot('14_large');time.sleep(3)
    run('windowsize',wid,1000,800);time.sleep(1);shot('15_resized')
    video.communicate(b'q',timeout=20);video=None
    Path('recording/gui_screenshots.json').write_text(json.dumps(marks,indent=2))
finally:
    if video and video.poll() is None:video.communicate(b'q',timeout=20)
    if app and app.poll() is None:app.terminate();app.wait(timeout=10)
    if x and x.poll() is None:x.terminate();x.wait(timeout=10)
