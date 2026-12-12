import os, pathlib, subprocess, tempfile, warnings
from PIL import Image, ImageOps
MAX_BYTES=8*1024*1024
SLOTS={'rc','insurance','licence','puc','service'}
Image.MAX_IMAGE_PIXELS=16_000_000
warnings.simplefilter('error', Image.DecompressionBombWarning)

def import_document(data,slot,root,can_commit=lambda:True):
    if slot not in SLOTS or not 0<len(data)<=MAX_BYTES: raise ValueError('Invalid slot or size')
    root.mkdir(mode=0o700,parents=True,exist_ok=True);os.chmod(root,0o700)
    with tempfile.TemporaryDirectory(prefix='.upload-',dir=root) as td:
        staging=pathlib.Path(td);out=staging/'ready';out.mkdir(mode=0o700)
        if data.startswith(b'%PDF-'):
            orig=out/'original.pdf';orig.write_bytes(data)
            info=subprocess.run(['pdfinfo',str(orig)],capture_output=True,text=True,timeout=10,check=True)
            pages=int(next(x.split(':',1)[1].strip() for x in info.stdout.splitlines() if x.startswith('Pages:')))
            if not 1<=pages<=8: raise ValueError('PDF must contain 1–8 pages')
            subprocess.run(['pdftoppm','-f','1','-l',str(pages),'-scale-to','1400','-png',str(orig),str(staging/'raster')],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=40,check=True)
            inputs=sorted(staging.glob('raster-*.png'))
            if len(inputs)!=pages: raise ValueError('PDF conversion failed')
        elif data.startswith(b'\x89PNG\r\n\x1a\n') or data.startswith(b'\xff\xd8\xff'):
            orig=out/('original.png' if data.startswith(b'\x89PNG') else 'original.jpg');orig.write_bytes(data);inputs=[orig]
        else: raise ValueError('Only PDF, PNG, JPEG accepted')
        for i,f in enumerate(inputs,1):
            with Image.open(f) as im:
                im=ImageOps.exif_transpose(im);im.thumbnail((1400,1400));im.convert('RGB').save(out/f'page-{i}.png',format='PNG')
        for f in out.iterdir(): os.chmod(f,0o600)
        if not can_commit(): raise ValueError("Approval/park state lost")
        target=root/slot;backup=staging/'old'
        if target.exists(): target.rename(backup)
        try: out.rename(target)
        except Exception:
            if backup.exists(): backup.rename(target)
            raise
    return len(inputs)

