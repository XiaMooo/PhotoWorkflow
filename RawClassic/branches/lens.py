"""Record the single correction stage per master, including opt-out."""
import hashlib,json

def digest(f):
    with f.open('rb') as stream:
        return hashlib.file_digest(stream,'sha256').hexdigest()

def record(f,stage):
    with (f.parent.parent/(f.name+'.lens.json')).open('x') as stream:
        json.dump(dict(stage=stage,sha256=digest(f)),stream)

def route(f):
    data=json.loads((f.parent.parent/(f.name+'.lens.json')).read_text())
    if data['stage'] not in ('spektralab','lightcraft','off') or data['sha256']!=digest(f):
        raise ValueError(f'Check correction history for {f}')
    return data['stage']

def apply(c,i,stage,fresh,before):
    optics=before['optics']
    target=stage=='lightcraft'
    if optics['lens_profile'] is target:
        return before
    if not fresh or not target:
        raise RuntimeError('Review existing lens edits before changing settings')
    if any(optics[k]!=0 for k in ('remove_ca','distortion','vignetting','ca_red','ca_blue','defringe_green_amount','defringe_purple_amount')):
        raise RuntimeError('Existing manual correction')
    c('select_photos',ids=[i],active=i)
    if c('doc_inspect')['library']['selection']['active']!=i or c('get_develop',id=i)!=before:
        raise RuntimeError('Photo changed')
    c('set_develop',id=i,settings={'optics':{'lens_profile':True}},label='Lens correction')
    after=c('get_develop',id=i)
    if after['optics']['lens_profile'] is not True:
        raise RuntimeError('Lens profile switch was not enabled')
    return after
