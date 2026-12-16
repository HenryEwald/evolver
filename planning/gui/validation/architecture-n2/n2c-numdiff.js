const fs=require('fs');const num=/-?\d+(?:\.\d+)?(?:e[-+]?\d+)?/g;
const load=p=>fs.readFileSync(p,'utf8').split(/\r?\n/).filter(l=>!l.includes('"id": "')).map(l=>l.replace(/\/\/.*@author.*/,''));
const a=load(process.argv[2]),b=load(process.argv[3]);
if(a.length!=b.length){console.log('line count differs',a.length,b.length);process.exit();}
let worst=0,nd=0,struct=0;
for(let i=0;i<a.length;i++){const x=a[i],y=b[i];if(x==y)continue;nd++;
 if(x.replace(num,'#')!=y.replace(num,'#')){struct++;if(struct<4)console.log('STRUCT',x.slice(0,150),'|',y.slice(0,150));continue;}
 const p=x.match(num),q=y.match(num);for(let k=0;k<p.length;k++)worst=Math.max(worst,Math.abs(+p[k]-+q[k]));}
console.log('lines',nd,'structural',struct,'max abs numeric change',worst);
