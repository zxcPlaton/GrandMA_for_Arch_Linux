'use strict';
// Read-only ext2 reader for the vendor's network-update image.
// Never mounts images, follows symlinks or executes extracted files.
const fs = require('node:fs');
const path = require('node:path');
class Ext2 {
  constructor(file) {
    this.fd=fs.openSync(file,'r'); this.fileSize=fs.fstatSync(this.fd).size;
    const s=this.read(1024,1024);
    if(s.readUInt16LE(56)!==0xef53) throw Error('Not ext2');
    this.blockSize=1024*2**s.readUInt32LE(24);
    this.inodesPerGroup=s.readUInt32LE(40);
    this.inodeSize=s.readUInt32LE(76)===0?128:s.readUInt16LE(88);
    this.gdt=(this.blockSize===1024?2:1)*this.blockSize;
    this.incompat=s.readUInt32LE(96);
    if(this.incompat & ~2) throw Error('Unsupported ext features: '+this.incompat.toString(16));
  }
  close(){fs.closeSync(this.fd);}
  read(offset,size){
    if(!Number.isSafeInteger(offset)||offset<0||offset+size>this.fileSize) throw Error('Out of image bounds');
    const b=Buffer.alloc(size); if(fs.readSync(this.fd,b,0,size,offset)!==size)throw Error('Short read');return b;
  }
  inode(ino){
    if(!Number.isInteger(ino)||ino<1)throw Error('Invalid inode');
    const group=Math.floor((ino-1)/this.inodesPerGroup),index=(ino-1)%this.inodesPerGroup;
    const table=this.read(this.gdt+group*32,32).readUInt32LE(8);
    const b=this.read(table*this.blockSize+index*this.inodeSize,this.inodeSize),mode=b.readUInt16LE(0),kind=mode&0xf000;
    const size=b.readUInt32LE(4)+(kind===0x8000?b.readUInt32LE(108)*2**32:0);
    return {ino,mode,kind,size,pointers:Array.from({length:15},(_,i)=>b.readUInt32LE(40+i*4)),inline:b.subarray(40,100),flags:b.readUInt32LE(32)};
  }
  blockNumber(inode,index){
    if(index<12)return inode.pointers[index];
    const n=this.blockSize/4;
    let i=index-12;
    const pointer=(block,slot)=>block===0?0:this.read(block*this.blockSize+slot*4,4).readUInt32LE(0);
    if(i<n)return pointer(inode.pointers[12],i);
    i-=n;
    if(i<n*n)return pointer(pointer(inode.pointers[13],Math.floor(i/n)),i%n);
    i-=n*n;
    if(i<n*n*n)return pointer(pointer(pointer(inode.pointers[14],Math.floor(i/(n*n))),Math.floor(i/n)%n),i%n);
    throw Error('File too large');
  }
  data(inode){
    if(inode.kind===0xa000&&inode.size<=60)return inode.inline.subarray(0,inode.size);
    if(inode.size>1024*1024*1024)throw Error('File exceeds reader memory budget');
    const b=Buffer.alloc(inode.size);
    for(let i=0;i*this.blockSize<inode.size;i++){
      const block=this.blockNumber(inode,i),length=Math.min(this.blockSize,inode.size-i*this.blockSize);
      if(block)this.read(block*this.blockSize,length).copy(b,i*this.blockSize);
    }
    return b;
  }
  entries(inode){
    if(inode.kind!==0x4000)throw Error('Not directory');
    const b=this.data(inode),out=[];
    for(let p=0;p<b.length;){
      const ino=b.readUInt32LE(p),len=b.readUInt16LE(p+4),nl=b[p+6];
      if(len<8||p+len>b.length||nl>len-8)throw Error('Bad directory record');
      const name=b.toString('utf8',p+8,p+8+nl);
      if(ino&&name!=='.'&&name!=='..')out.push({ino,name});p+=len;
    } return out;
  }
  list(){
    const out=[],seen=new Set();
    const walk=(ino,p)=>{
      const node=this.inode(ino);out.push({path:p,ino,mode:node.mode.toString(8),kind:node.kind===0x4000?'directory':node.kind===0x8000?'file':node.kind===0xa000?'symlink':'other',size:node.size});
      if(node.kind===0x4000){if(seen.has(ino))throw Error('Directory cycle');seen.add(ino);for(const e of this.entries(node))walk(e.ino,p==='/'?'/'+e.name:p+'/'+e.name);}
    };walk(2,'/');return out;
  }
  lookup(p){
    let node=this.inode(2);
    for(const name of p.split('/').filter(Boolean)){
      if(name==='.'||name==='..')throw Error('Refusing ambiguous path');
      const e=this.entries(node).find(e=>e.name===name);if(!e)throw Error('Missing: '+p);node=this.inode(e.ino);
    }return node;
  }
}
if(require.main===module){
 const [image,command,source,destination]=process.argv.slice(2);const ext=new Ext2(image);
 try{
  if(command==='list')console.log(JSON.stringify({blockSize:ext.blockSize,inodeSize:ext.inodeSize,entries:ext.list()},null,2));
  else if(command==='extract'){
   const inode=ext.lookup(source);if(inode.kind!==0x8000)throw Error('Only regular files may be extracted');
   fs.mkdirSync(path.dirname(destination),{recursive:true});fs.writeFileSync(destination,ext.data(inode),{flag:'wx'});
   console.log(JSON.stringify({source,destination,bytes:inode.size}));
  }else throw Error('Usage: ext2-read.cjs image list | image extract /source destination');
 }finally{ext.close();}
}
module.exports={Ext2};
