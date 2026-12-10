'use strict';
// Rebase official Arch bootstrap tar to a filesystem root without extracting on NTFS.
const fs=require('node:fs');
const [source,dest]=process.argv.slice(2),b=fs.readFileSync(source),prefix='root.x86_64/';
let offset=0,count=0;
const get=(h,p,n)=>h.toString('utf8',p,p+n).replace(/\0.*$/s,'');
const put=(h,p,n,s)=>{if(Buffer.byteLength(s)>n)throw Error('Tar field too long');h.fill(0,p,p+n);h.write(s,p,n,'utf8');};
while(offset+512<=b.length&&b[offset]){
 const h=b.subarray(offset,offset+512),size=parseInt(get(h,124,12).trim(),8)||0,type=String.fromCharCode(h[156]);
 if(!Number.isSafeInteger(size)||size<0||offset+512+size>b.length)throw Error('Bad tar entry');
 const pre=get(h,345,155),name=get(h,0,100),full=pre?pre+'/'+name:name;
 if(!full.startsWith(prefix)&&!['pkglist.x86_64.txt','version'].includes(full))throw Error('Outside bootstrap root: '+full);
 const rebased='./'+(full.startsWith(prefix)?full.slice(prefix.length):full);
 if(Buffer.byteLength(rebased)<=100){put(h,0,100,rebased);put(h,345,155,'');}
 else {const cut=rebased.lastIndexOf('/');put(h,345,155,rebased.slice(0,cut));put(h,0,100,rebased.slice(cut+1));}
 if(type==='1'){
  const link=get(h,157,100);if(!link.startsWith(prefix))throw Error('Hardlink outside bootstrap root');
  put(h,157,100,'./'+link.slice(prefix.length));
 }
 if(type==='x'&&b.toString('utf8',offset+512,offset+512+size).includes(prefix))throw Error('PAX path requires rebasing');
 h.fill(32,148,156);let sum=0;for(const byte of h)sum+=byte;
 h.write(sum.toString(8).padStart(6,'0')+'\0 ',148,8,'ascii');
 offset+=512+Math.ceil(size/512)*512;count++;
}
fs.writeFileSync(dest,b,{flag:'wx'});console.log(JSON.stringify({entries:count,dest}));
