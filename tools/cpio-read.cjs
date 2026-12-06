'use strict';
// Offline newc CPIO inventory/extraction: never creates device nodes or follows links.
const fs=require('node:fs'),path=require('node:path');
function* entries(b){
 let off=0;
 while(off+110<=b.length){
  const start=off,header=b.toString('ascii',off,off+110);
  if(!/^07070[12][0-9a-f]{104}$/i.test(header))throw Error('Invalid newc header at '+off);
  const field=i=>parseInt(header.slice(6+i*8,14+i*8),16);
  const mode=field(1),size=field(6),nameSize=field(11);
  if(nameSize<1||off+110+nameSize>b.length)throw Error('Invalid filename');
  const name=b.toString('utf8',off+110,off+110+nameSize-1);
  off=Math.ceil((off+110+nameSize)/4)*4;
  if(off+size>b.length)throw Error('Invalid data bounds');
  if(name==='TRAILER!!!')return;
  yield {name,mode,size,offset:off,headerOffset:start};
  off=Math.ceil((off+size)/4)*4;
 }
 throw Error('Missing CPIO trailer');
}
if(require.main===module){
 const [file,command,destination,...prefixes]=process.argv.slice(2),b=fs.readFileSync(file);
 const all=[...entries(b)];
 if(command==='list')console.log(JSON.stringify(all,null,2));
 else if(command==='extract'){
  const root=path.resolve(destination);fs.mkdirSync(root,{recursive:true});let count=0;
  for(const e of all){
   const n=e.name.replace(/^\.\//,'');
   if(prefixes.length&&!prefixes.some(p=>n===p||n.startsWith(p+'/')))continue;
   if(n==='.'||n==='')continue;
   if(n.startsWith('/')||n.includes('\\')||n.split('/').includes('..')||n.includes(':'))throw Error('Unsafe archive name');
   const target=path.resolve(root,n);if(!target.startsWith(root+path.sep))throw Error('Escaping root');
   if((e.mode&0xf000)===0x4000)fs.mkdirSync(target,{recursive:true});
   else if((e.mode&0xf000)===0x8000){fs.mkdirSync(path.dirname(target),{recursive:true});fs.writeFileSync(target,b.subarray(e.offset,e.offset+e.size),{flag:'wx'});count++;}
  }console.log(JSON.stringify({extractedRegularFiles:count,linksAndDevicesSkipped:true}));
 }else throw Error('Usage: cpio-read.cjs image list | image extract destination [prefix ...]');
}
module.exports={entries};
