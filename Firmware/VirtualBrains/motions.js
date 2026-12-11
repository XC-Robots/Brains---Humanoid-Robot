// Declarative motion data and a deterministic sampler. Angles are degrees.
// An LLM requests an emotion/level; it never supplies individual servo targets.
export function intensity(level=2){
 if(!Number.isInteger(level)||level<1||level>3)throw Error('Motion level must be an integer from 1 to 3.');
 return {level,speed:[.8,1,1.3][level-1],exaggeration:[.5,1,1.5][level-1]};
}
export const nervous = {
 version:1, emotion:'nervous', loopSeconds:13.6, blendSeconds:1.8,
 levels:[
  {knee:22,lean:4,shoulder:5,elbow:56,glance:0.65,waist:0.65},
  {knee:32,lean:6,shoulder:8,elbow:60,glance:0.85,waist:0.85},
  {knee:42,lean:8,shoulder:11,elbow:64,glance:1,waist:1}
 ],
 // Unevenly spaced glances with still holds: alert, not a metronome.
 gaze:[[0,0,0],[0.7,-17,-1],[2.1,-17,-1],[2.65,8,2],[3.9,8,2],
       [4.65,-6,0],[5.6,-6,0],[6.3,-21,-2],[7.5,-21,-2],
       [8.15,10,1],[9.8,10,1],[10.65,-10,0],[12,-10,0],[13.6,0,0]]
};
export const ease=t=>{t=Math.max(0,Math.min(1,t));return t*t*t*(t*(t*6-15)+10);};
function gazeAt(t){
 const d=nervous.loopSeconds;t=((t%d)+d)%d;
 const points=nervous.gaze;
 for(let i=1;i<points.length;i++)if(t<=points[i][0]){
  const a=points[i-1],b=points[i],s=ease((t-a[0])/(b[0]-a[0]));
  return [a[1]+(b[1]-a[1])*s,a[2]+(b[2]-a[2])*s];
 }
 return [0,0];
}
export function sampleNervous(t,level=2){
 if(!Number.isInteger(level)||level<1||level>3||!Number.isFinite(t))throw Error('Nervous requires level 1, 2 or 3 and finite time.');
 const l=nervous.levels[level-1],g=gazeAt(t),follow=gazeAt(t-.38);
 const breath=Math.sin(t*2*Math.PI/(nervous.loopSeconds/3)),fidget=Math.sin(t*2*Math.PI/6.8+.6);
 const pose={waist:follow[0]*.3*l.waist,head_yaw:g[0]*l.glance,
  head_pitch:-3+g[1]*l.glance+breath*.35,jaw:1.2+breath*.7};
 for(const [side,sign] of [['left',1],['right',-1]]){
  pose[side+'_hip_roll']=0;pose[side+'_ankle_roll']=0;
  pose[side+'_hip_pitch']=-l.knee/2-l.lean;
  pose[side+'_knee']=l.knee;pose[side+'_ankle_pitch']=-l.knee/2;
  pose[side+'_shoulder_yaw']=-sign*(l.shoulder+fidget*.6);
  pose[side+'_shoulder_pitch']=-4-breath*.5;
  pose[side+'_elbow']=-l.elbow+sign*1.5+breath*.7;
 }
 return {angles:pose,lean:l.lean};
}
export function parseEmotion(command){
 if(!command||command.emotion!=='nervous'||!Number.isInteger(command.level)||command.level<1||command.level>3)throw Error('Expected {emotion:"nervous", level:1, 2 or 3}.');
 return {emotion:command.emotion,level:command.level};
}

export function sampleNeutral(){
 const angles={waist:0,head_yaw:0,head_pitch:-2,jaw:0};
 for(const [side,sign] of [['left',1],['right',-1]]){
  Object.assign(angles,{[side+'_hip_roll']:0,[side+'_hip_pitch']:-13.5,
   [side+'_knee']:20,[side+'_ankle_pitch']:-10,[side+'_ankle_roll']:0,
   [side+'_shoulder_yaw']:-sign*3,[side+'_shoulder_pitch']:-3,[side+'_elbow']:-32});
 }return {angles,lean:3.5};
}
export const wave={version:2,action:'wave',defaultLevel:2,
 description:'One parameterized wave; intensity scales speed, sweep count and range within the rig limits.'};
export function waveSettings(level=2){
 const p=intensity(level),sweeps=[2,3,5][level-1],sweepEnd=2.8+1.4*sweeps;
 return {...p,sweeps,sweepEnd,duration:(sweepEnd+2.8)/p.speed,
  blendSeconds:1.5/p.speed,elbowMin:50+20*p.exaggeration,
  elbowMax:50-20*p.exaggeration,shoulder:[34,44,44][level-1],
  lift:[85,95,95][level-1],waist:[7,10,12][level-1]};
}
export function sampleWave(t,arm='right',level=2){
 if(!['left','right'].includes(arm)||!Number.isFinite(t))throw Error('Wave requires left or right arm and finite time.');
 const p=waveSettings(level);t*=p.speed;
 const pose=sampleNeutral(),side=arm,sign=side==='left'?1:-1;
 const ramp=(a,b)=>ease((t-a)/(b-a));
 const open=ramp(0,1.4)*(1-ramp(p.sweepEnd+1.4,p.sweepEnd+2.8));
 const lift=ramp(1.4,2.8)*(1-ramp(p.sweepEnd,p.sweepEnd+1.4));
 const sweep=t<2.8?0:t>p.sweepEnd?0:(1-Math.cos((t-2.8)/1.4*Math.PI*2))/2;
 pose.angles[side+'_shoulder_yaw']=(-3+(p.shoulder+3)*open)*sign;
 pose.angles[side+'_shoulder_pitch']=-3+(-p.lift+3)*lift;
 pose.angles[side+'_elbow']=-32+(-p.elbowMin+32)*lift+(p.elbowMin-p.elbowMax)*sweep;
 pose.angles.waist=-sign*p.waist*open;
 // Counterturn to keep the gaze near its initial direction. No face tracking.
 pose.angles.head_yaw=sign*p.waist*open;
 return pose;
}
function baseMotionSpec(command){
 if(!command||typeof command!=='object')throw Error('Expected a motion command.');
 const p=intensity(command.level??2);command={...command,level:p.level};
 if(command.emotion==='excited'||command.action==='jig'){
  const settings=jigSettings(p.level);
  return {command:{emotion:'excited',level:p.level},label:'Excited jig / level '+p.level,duration:settings.duration,blend:1.2/p.speed,poseTime:1.55/p.speed,loop:false,sample:t=>sampleExcited(t,p.level)};
 }
 if(command?.action==='wave'){
  const arm=command.arm??'right';if(!['left','right'].includes(arm))throw Error('Wave arm must be left or right.');
  const settings=waveSettings(p.level);
  return {command:{action:'wave',arm,level:p.level},label:arm+' wave / level '+p.level,duration:settings.duration,blend:settings.blendSeconds,poseTime:3/p.speed,loop:false,sample:t=>sampleWave(t,arm,p.level)};
 }
 if(command?.action==='rest')return {command:{action:'rest',level:p.level},label:'Neutral stance / level '+p.level,duration:1.8/p.speed,blend:1.8/p.speed,loop:false,sample:sampleNeutral};
 const c=parseEmotion(command);return {command:c,label:'Nervous / level '+c.level,duration:nervous.loopSeconds,blend:nervous.blendSeconds,loop:true,sample:t=>sampleNervous(t,c.level)};
}

// Same integer hash as firmware. Smooth interpolation makes variation continuous,
// deterministic for scrubbing, and independent of browser/servo update rates.
function noiseValue(seed,channel,index){
 let x=(seed^Math.imul(channel,0x9e3779b9)^Math.imul(index,0x85ebca6b))>>>0;
 x^=x>>>16;x=Math.imul(x,0x7feb352d);x^=x>>>15;x=Math.imul(x,0x846ca68b);x^=x>>>16;
 return (x&65535)/32767.5-1;
}
export function smoothNoise(seed,channel,t){const i=Math.floor(t),s=ease(t-i);return noiseValue(seed,channel,i)*(1-s)+noiseValue(seed,channel,i+1)*s;}
export const expressiveKinds=['idle','listen','curious','thinking','nod','shake','shrug'];
export function motionStyle(command){
 const p={seed:command.seed??0,variation:command.variation??0,tempo:command.tempo??100,gaze:command.gaze??0};
 for(const [key,lo,hi] of [['seed',0,65535],['variation',0,100],['tempo',50,150],['gaze',-10,10]])
  if(!Number.isInteger(p[key])||p[key]<lo||p[key]>hi)throw Error(`${key} must be an integer ${lo} to ${hi}`);
 return p;
}
function expressiveSpec(command){
 const kind=command.action??command.emotion,l=command.level,loop=['idle','listen','curious','thinking'].includes(kind),speed=intensity(l).speed;
 const duration=loop?16:(kind==='shrug'?4.2:3.6)/speed,seed=command.seed??0;
 return {command:{emotion:kind,level:l},label:kind[0].toUpperCase()+kind.slice(1)+' / level '+l,duration,blend:1.2/speed,loop,poseTime:1.5/speed,sample:t=>{
  const pose=sampleNeutral(),a=pose.angles; if(!loop)t=Math.min(duration,t);
  const breathe=Math.sin(t*2*Math.PI/4.7),g=smoothNoise(seed,11,t/3.9);
  if(loop){
   a.head_pitch+=.4*breathe;a.left_shoulder_pitch-=.3*breathe;a.right_shoulder_pitch-=.3*breathe;
   if(kind==='idle'){a.head_yaw=g*(1+l);a.waist=smoothNoise(seed,11,(t-.5)/3.9)*.6*l;}
   if(kind==='listen'){a.head_pitch=-3-l+.3*breathe;a.head_yaw=g*l;a.left_elbow-=2*l;a.right_elbow-=2*l;}
   if(kind==='curious'){a.head_yaw=g*(4+2*l);a.head_pitch=-4-2*l+smoothNoise(seed,12,t/4.1)*l;a.waist=smoothNoise(seed,11,(t-.5)/3.9)*2*l;a.left_elbow=-38-3*l;}
   if(kind==='thinking'){a.head_yaw=-4+g*2*l;a.head_pitch=-5-2*l+smoothNoise(seed,12,t/4.1);a.right_elbow=-48-6*l;a.right_shoulder_pitch=-10-3*l;}
  }else{
   const u=t*speed,d=duration*speed,envelope=ease(u/.7)*(1-ease((u-(d-.7))/.7)),osc=Math.sin(2*Math.PI*u/(1.3-.1*l));
   if(kind==='nod')a.head_pitch-=envelope*(2+l)*(1-Math.cos(2*Math.PI*u/(1.3-.1*l)))/2;
   if(kind==='shake')a.head_yaw=envelope*(3+2*l)*osc;
   if(kind==='shrug'){a.left_shoulder_pitch-=envelope*(8+4*l);a.right_shoulder_pitch-=envelope*(8+4*l);a.left_elbow-=envelope*(5+5*l);a.right_elbow-=envelope*(5+5*l);a.head_pitch-=envelope*2;}
  }return pose;
 }};
}
export function motionSpec(command){
 if(!command||typeof command!=='object')throw Error('Expected a motion command.');
 const style=motionStyle(command),level=intensity(command.level??2).level,kind=command.action??command.emotion;
 const base=expressiveKinds.includes(kind)?expressiveSpec({...command,level}):baseMotionSpec(command);
 const tempo=style.tempo/100,v=style.variation/100;
 return {...base,command:{...base.command,...style},duration:base.duration/tempo,blend:base.blend/tempo,poseTime:(base.poseTime??0)/tempo,
  sample:seconds=>{
   if(!Number.isFinite(seconds))throw Error('Motion time must be finite');
   let t=Math.max(0,seconds)*tempo;if(!base.loop)t=Math.min(t,base.duration);
   const pose=base.sample(t),a=pose.angles;
   if(kind==='nervous'){
    const glance=nervous.levels[level-1].glance;
    a.head_yaw=a.head_yaw*(1-v)+(-6+14*smoothNoise(style.seed,1,t/2.7))*v*glance;
    a.waist=a.waist*(1-v)+(-6+14*smoothNoise(style.seed,1,(t-.38)/2.7))*.3*v*glance;
   }
   const envelope=base.loop?ease(t/.8):ease(t/.8)*(1-ease((t-(base.duration-.8))/.8));
   if(kind!=='rest'){
    a.head_yaw+=envelope*(v*2*smoothNoise(style.seed,21,t/3.1)+style.gaze);
    a.head_pitch+=envelope*v*.6*smoothNoise(style.seed,22,t/2.3);
    a.left_shoulder_pitch+=envelope*v*.7*smoothNoise(style.seed,23,t/3.3);a.right_shoulder_pitch+=envelope*v*.7*smoothNoise(style.seed,24,t/3.7);
    a.left_elbow+=envelope*v*1.4*smoothNoise(style.seed,25,t/2.9);a.right_elbow+=envelope*v*1.4*smoothNoise(style.seed,26,t/3.2);
   }return pose;
  }};
}

export function jigSettings(level=2){
 const p=intensity(level),cycles=[3,4,5][level-1],period=1.25;
 return {...p,cycles,period,duration:(2.4+cycles*period)/p.speed,
  kneeLift:[8,14,20][level-1],bounce:[3,5,7][level-1],
  armPump:[5,8,12][level-1],elbowSwing:[8,12,18][level-1],waist:[4,7,10][level-1]};
}
export function sampleExcited(t,level=2){
 if(!Number.isFinite(t))throw Error('Excited jig requires finite time.');
 const p=jigSettings(level),u=t*p.speed,end=1.2+p.cycles*p.period;
 const envelope=ease(u/1.2)*(1-ease((u-end)/1.2));
 const phase=Math.max(0,Math.min(u-1.2,end-1.2))/p.period*2*Math.PI;
 const gain=ease((u-1.2)/.3)*(1-ease((u-(end-.3))/.3));
 const pose=sampleNeutral(),beat=Math.sin(phase)*gain,bob=(1-Math.cos(2*phase))/2*gain;
 pose.ground=envelope;pose.lean+=1.5*envelope;
 for(const [side,sign] of [['left',1],['right',-1]]){
  const lift=Math.pow(Math.max(0,sign*beat),3);
  const knee=20+envelope*(p.bounce*bob+p.kneeLift*lift);
  pose.angles[side+'_knee']=knee;pose.angles[side+'_hip_pitch']=-knee/2-pose.lean;pose.angles[side+'_ankle_pitch']=-knee/2;
  pose.angles[side+'_shoulder_yaw']=sign*(-3+envelope*(10+3*sign*beat));
  pose.angles[side+'_shoulder_pitch']=-3+envelope*(-17-sign*p.armPump*beat);
  pose.angles[side+'_elbow']=-32+envelope*(-30+sign*p.elbowSwing*Math.sin(phase-.3)*gain);
 }
 pose.angles.waist=envelope*p.waist*Math.sin(phase-.2)*gain;
 pose.angles.head_yaw=-pose.angles.waist*.45;
 pose.angles.head_pitch=-2+envelope*(-1+1.5*bob);
 pose.angles.jaw=envelope*(2+2*bob);
 return pose;
}
