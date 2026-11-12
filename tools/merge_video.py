from pathlib import Path
import subprocess,shutil,os
root=Path(__file__).resolve().parents[1];os.chdir(root)
ff=str(next((root/'vendor/python/imageio_ffmpeg/binaries').glob('ffmpeg-*')))
console=Path('recording/console_demo.mp4')
if not console.exists():shutil.copyfile('recording/demo.mp4',console)
with open('recording/merge.log','w') as log:
    subprocess.run([ff,'-y','-i',str(console),'-i','recording/gui_demo.mp4','-filter_complex',
        '[0:v]setsar=1,setpts=PTS-STARTPTS[a];[1:v]scale=1364:1000,pad=1440:1000:38:0:color=white,setsar=1,setpts=PTS-STARTPTS[b];[a][b]concat=n=2:v=1:a=0[out]',
        '-map','[out]','-r','12','-c:v','libx264','-preset','veryfast','-crf','19','-pix_fmt','yuv420p','-movflags','+faststart','recording/demo.next.mp4'],stdout=log,stderr=log,check=True)
os.replace('recording/demo.next.mp4','recording/demo.mp4')
print('Combined console and GUI video saved.')
