"""Verify private packages and emit sanitized, fully expanded Termux procedures."""
from pathlib import Path
import sys,re,hashlib,gzip,subprocess,json,zipfile
root=Path(sys.argv[1]).resolve()
p=Path(__file__).resolve().parent
template=(p.parent/'ui-k450-completion/PASSIVE-MOBILE.md').read_text()
hashes={'active':'95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16'}
report=['# K451 private transfer inventory','','All byte counts are decimal. SHA-256 covers each complete file. No device test has run. Start with [C](C-MOBILE.md). The default sequence is C → L → I. WARM is optional after C.','','Build inputs use investigation baseline `be28aa920ecec449ee564d20543e0b8e83422452` plus the staging scripts in this revision. See [the experiment record](K451-build.md).']
def sha(f):return hashlib.sha256(f.read_bytes()).hexdigest()
for name in ('c','warm','l','i'):
    out=root/name
    files=[out/f'k451-{name}-a.img',out/f'k451-{name}-a.img.gz']+sorted(out.glob('k451-*.zip'))
    img,gz,*parts=files
    assert len(parts)==4 and img.stat().st_size==67108864
    subprocess.run(['sha256sum','-c','SHA256SUMS'],cwd=out,check=True)
    for j,f in enumerate(parts,1):
        with zipfile.ZipFile(f) as z:assert z.namelist()==[gz.name+'.part-%02d'%j] and z.testzip() is None
    assert b''.join(subprocess.check_output(['unzip','-p',f,gz.name+'.part-%02d'%j]) for j,f in enumerate(parts,1))==gz.read_bytes()
    assert gzip.decompress(gz.read_bytes())==img.read_bytes()
    hashes[name]=sha(img)
    comp=json.loads((out/'VALIDATED').read_text())['components']
    assert all(sha(out/k)==v for k,v in comp.items())
    label=name.upper()
    report+=['',f'## [K451-{label}]({label}-MOBILE.md)','','| File | Bytes | SHA-256 |','|---|---:|---|']
    for f in files+[out/k for k in comp]+[out/'root.apfs',out/'lapis_count',out/'root/bin/var_store.real',out/'root/etc/rc']:
        report.append(f'| `{f.relative_to(out)}` | {f.stat().st_size} | `{sha(f)}` |')
    prev={'c':'active','l':'c','warm':'c','i':'l'}[name]
    doc=template.replace('K450 Isolated','K450 Active' if name=='c' else 'K451-'+prev.upper())
    doc=doc.replace('K450 Passive','K451-'+label).replace('K450-PASSIVE','K451-'+label).replace('k450-passive','k451-'+name)
    for original,value in zip(dict.fromkeys(re.findall('[0-9a-f]{64}',template)),[hashes[prev],sha(gz),*map(sha,parts),sha(img)]):
        doc=doc.replace(original,value)
    doc=doc.replace('26968640',str(gz.stat().st_size)).replace('cd /sdcard/Download\n','cd /sdcard/Download || exit 1\n')
    if name=='warm':doc=doc.replace('COLD requested','WARM selected')
    if name=='l':
        blocks=doc[doc.index('## Device check'):doc.index('Before manual reboot')]
        doc=doc.replace('## Device check','## From C only\n\nSkip to the alternative below if WARM is installed.\n\n## Device check')
        doc=doc.replace('Before manual reboot','## Alternative from WARM only\n\nSkip if you already flashed L. Never run both routes.\n\n'+blocks.replace(hashes[prev],hashes['warm'])+'## Common readback\n\nBefore manual reboot')
    start=doc.index('## Observation')
    end=doc.rindex('```bash',0,doc.index('collect-sweetlog.sh'))
    schedule=doc[doc.index('- 0–25s'):doc.index('If an interface remains')]
    if name=='i':schedule='Leave untouched for 180 seconds after the first Lock Screen. Record any crash, brightness change or flicker. Then return manually to Android. Check eight child outcomes, ten runs, stale skips, requests, IRQ confirmations and fault records.\n'
    mode={'c':'COLD requested with the existing storage guard. Record COUNT, VM, budget flags and receipt even when rejected.','warm':'WARM, with the same C binaries. This preserves whatever state currently exists. It cannot guarantee that a previous save succeeded.','l':'COLD requested. Intrusive transfers and sample-count queries can alter submission order and timing.','i':'COLD requested. This is the only candidate kernel.'}[name]
    doc=doc[:start]+'''## Observation

Only after independent readback passes, reboot manually and choose iOS with Volume Up at the existing prompt. '''+mode+'''
Time from first Lock Screen. Record logo and Lock Screen times separately. If black, time from logo disappearance and avoid blind actions. Keep lighting matched and note actual gestures, flicker, brightness and whether frames visibly change. Allow for fresh compilation.

'''+schedule+'''
Collect immediately on Android before the next experiment.

'''+doc[end:]
    doc=doc[:doc.index('Send SWEETLOG')]+'''Send the original SWEETLOG privately with its SHA-256 and timings. Require successful initialization, empty active directories, ordered graphics startup, initial misses and fresh compilations for any COLD claim. WARM is a separate control. No routine stock restore between verified tests. For explicit recovery from this exact image only, paste the following interactive command alone.

'''+doc[doc.rindex('```bash',0,doc.index('restore-stock.sh')):]
    for block in re.findall(r'```bash\n(.*?)```',doc,re.S):
        subprocess.run(['bash','-n'],input=block,text=True,check=True)
        if 'flash-test.sh --from' in block:assert len(block.strip().splitlines())==1
    assert hashes[name] in doc and hashes[prev] in doc and '93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90' in doc
    (p/f'{label}-MOBILE.md').write_text(doc)
(p/'ARTIFACTS.md').write_text('\n'.join(report)+'\n')
