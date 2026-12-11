"""Generate test expectations using JS formulas; never linked into firmware."""
import hashlib,json,pathlib,sys
root=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root.parent/'.viewer-test-deps'))
from playwright.sync_api import sync_playwright
source=(root.parent/'VirtualBrains/motions.js').read_text(encoding='utf-8')
names=[j['id'] for j in json.loads((root.parent/'VirtualBrains/rig.json').read_text())['joints']]
with sync_playwright() as p:
    browser=p.chromium.launch(channel='msedge',headless=True)
    page=browser.new_page()
    cases=page.evaluate('names=>{'+source.replace('export ','')+'''
      const cases=[];
      for(const kind of ['neutral','nervous','excited','wave',...expressiveKinds])for(const level of [1,2,3])
       for(const arm of kind==='wave'?['right','left']:['right'])for(const styled of [false,true]){
        const command=kind==='neutral'?{action:'rest',level}:kind==='wave'?{action:'wave',level,arm}:{emotion:kind,level};
        if(styled)Object.assign(command,{seed:4312,variation:70,tempo:125,gaze:-3});
        const spec=motionSpec(command),duration=Math.ceil(spec.duration*1000);
        for(const ms of [173,Math.floor(duration/3),duration+251]){
         const frame=spec.sample(ms/1000);
         const line=`sample ${kind} ${level} ${ms}${kind==='wave'?' '+arm:''}${styled?' seed=4312 v=70 speed=125 gaze=-3':''}`;
         cases.push({line,angles:names.map(n=>frame.angles[n])});
        }
       }
      return cases;
    }''',names)
    browser.close()
data={'source_sha256':hashlib.sha256(source.encode()).hexdigest(),'joints':names,'cases':cases}
(root/'tools/preset_reference.json').write_text(json.dumps(data,separators=(',',':')),encoding='utf-8')
print('Generated',len(cases),'cross-language test samples (not firmware tables).')
