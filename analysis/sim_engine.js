const fs=require('fs'),S=process.argv[2],A=+process.argv[3];
const html=fs.readFileSync('/home/user/SMPL-LVL/index.html','utf8');
const code=html.match(/const WORKLET=`([\s\S]*?)`;/)[1];
let P;global.sampleRate=48000;global.AudioWorkletProcessor=class{constructor(){this.port={postMessage(){}}}};
global.registerProcessor=(n,c)=>P=c;eval(code);
const p=new P();const x=new Float32Array(fs.readFileSync(S+'/'+(process.argv[7]||'p1.f32')).buffer.slice(0));
const y=new Float32Array(x.length);
for(let i=0;i+128<=x.length;i+=128){const o=[new Float32Array(128)];p.process([[x.subarray(i,i+128)]],[o],{amount:[A],bypass:[0],target:[-18],ratio:[3],gate:[-43],lcf:[+(process.argv[4]||0)],lcpost:[0],shape:[+(process.argv[5]||0)],tone:[+(process.argv[6]||1)],speed:[+(process.argv[8]||.4)],range:[+(process.argv[9]||6)]});y.set(o[0],i)}
fs.writeFileSync(S+'/sim_out.f32',Buffer.from(y.buffer));console.log('cal',p.cal.toFixed(2));
