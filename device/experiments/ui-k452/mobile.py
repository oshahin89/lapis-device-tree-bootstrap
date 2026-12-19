"""Verify private packages and emit sanitized, fully expanded Termux procedures."""
from pathlib import Path
import sys,re,hashlib,gzip,subprocess,json,zipfile
root=Path(sys.argv[1]).resolve()
p=Path(__file__).resolve().parent
template=(p.parent/'ui-k450-completion/PASSIVE-MOBILE.md').read_text()
hashes={'active':'15905ec0e0e6cf2b44d88b5fab8ecc8e0524871fdff98479be95b6e20747e69b'}
report=['# K452 private transfer inventory','','All byte counts are decimal. SHA-256 covers each complete file. No device test has run. Start with [I](I-MOBILE.md) from verified K451-I. The sequence is I → O → G → L. Stop on any mismatch.','','Build inputs use baseline `7cf1a1ce56d98c05e9fbe805eb6ce167e2fea55c` plus the staging scripts in this revision. See [the experiment record](README.md).']
def sha(f):return hashlib.sha256(f.read_bytes()).hexdigest()
for name in ('i','o','g','l'):
    out=root/name
    files=[out/f'k452-{name}-a.img',out/f'k452-{name}-a.img.gz']+sorted(out.glob('k452-*.zip'))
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
    report+=['',f'## [K452-{label}]({label}-MOBILE.md)','','| File | Bytes | SHA-256 |','|---|---:|---|']
    for f in files+[out/k for k in comp]+[out/'root.apfs',out/'lapis_count',out/'root/bin/var_store.real',out/'root/etc/rc']:
        report.append(f'| `{f.relative_to(out)}` | {f.stat().st_size} | `{sha(f)}` |')
    prev={'i':'active','o':'i','g':'o','l':'g'}[name]
    doc=template.replace('K450 Isolated','K451-I' if name=='i' else 'K452-'+prev.upper())
    doc=doc.replace('K450 Passive','K452-'+label).replace('K450-PASSIVE','K452-'+label).replace('k450-passive','k452-'+name)
    for original,value in zip(dict.fromkeys(re.findall('[0-9a-f]{64}',template)),[hashes[prev],sha(gz),*map(sha,parts),sha(img)]):
        doc=doc.replace(original,value)
    doc=doc.replace('26968640',str(gz.stat().st_size)).replace('cd /sdcard/Download\n','cd /sdcard/Download || exit 1\n')
    start=doc.index('## Observation')
    end=doc.rindex('```bash',0,doc.index('collect-sweetlog.sh'))
    schedule=doc[doc.index('- 0–25s'):doc.index('If an interface remains')]
    if name in ('i','o'):schedule='Leave untouched for 180 seconds after the first Lock Screen. Record any crash, brightness change or flicker. Then return manually to Android. Check eight child outcomes, ten runs, stale skips, requests, IRQ confirmations and fault records.\n'
    mode='COLD requested under the original fail-closed storage guard. '+{
        'i':'Isolated shifted timeline with K451-I kernel.',
        'o':'Original timeline with observer interventions. Check calibrated sample, second read, backing and no-draw controls.',
        'g':'Passive live compositor with shifted timeline. Compare against K451-C.',
        'l':'Original timeline with intrusive sample queries and readbacks. Check armed, candidate, rejection and end records.'}[name]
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
    import tempfile
    with tempfile.TemporaryDirectory() as folder:
        for part in parts:(Path(folder)/part.name).symlink_to(part)
        for block in re.findall(r'```bash\n(.*?)```',doc,re.S)[:2]:
            assert 'su ' not in block and '/dev/' not in block
            subprocess.run(['bash','-e'],input=block.replace('/sdcard/Download',folder),text=True,check=True)
        assert sha(Path(folder)/'LapisLab/images'/img.name)==sha(img)
    (p/f'{label}-MOBILE.md').write_text(doc)
(p/'ARTIFACTS.md').write_text('\n'.join(report)+'\n')
