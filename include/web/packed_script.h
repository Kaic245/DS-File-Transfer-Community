#pragma once
static const char packedScript[] = R"JS(
(function(){
'use strict';
const file=document.getElementById('file'), btn=document.getElementById('send');
const bar=document.getElementById('bar'), msg=document.getElementById('msg');
const report=document.getElementById('report');
const controls=document.createElement('div');
controls.innerHTML='<label>Nome no microSD <input id="destName" type="text" maxlength="100" placeholder="Nome do arquivo"></label><br><label><input id="smart" type="checkbox" checked> Compactacao LZ4 automatica</label><br><button id="copyReport">Copiar relatorio completo</button><textarea id="copyText" readonly hidden style="width:100%;height:12em"></textarea>';
btn.parentNode.insertBefore(controls,btn);
const smart=document.getElementById('smart'), copy=document.getElementById('copyReport');
const dest=document.getElementById('destName');
file.addEventListener('change',()=>{dest.value=file.files[0]?file.files[0].name:'';});
const utf8=new TextEncoder();
async function availableName(name){
 if(!name || utf8.encode(name).length>100 || /[\\/:*?"<>|\x00-\x1f]/.test(name) || /[. ]$/.test(name))
  throw Error('Nome invalido. Escolha outro nome para o microSD.');
 const dot=name.lastIndexOf('.'), base=dot>0?name.slice(0,dot):name, ext=dot>0?name.slice(dot):'';
 for(let i=1;i<=100;i++){
  const suffix=i===1?'':' ('+i+')';
  let stem=base;
  while(stem && utf8.encode(stem+suffix+ext).length>100)stem=Array.from(stem).slice(0,-1).join('');
  const candidate=stem+suffix+ext;
  if(!stem || utf8.encode(candidate).length>100)throw Error('Nome muito longo.');
  const controller=new AbortController(), timer=setTimeout(()=>controller.abort(),10000);
  try{
   const r=await fetch('/api/check?name='+encodeURIComponent(candidate),{cache:'no-store',signal:controller.signal});
   if(r.status===200)return candidate;
   if(r.status!==409)throw Error('Nao foi possivel consultar o microSD: '+await r.text());
  }finally{clearTimeout(timer);}
 }
 throw Error('Muitos arquivos com esse nome. Escolha outro nome.');
}
const history=[];
let busy=false;
const table=new Uint32Array(256);
for(let i=0;i<256;i++){let c=i;for(let j=0;j<8;j++)c=(c>>>1)^((c&1)?0xedb88320:0);table[i]=c>>>0;}
function crc(a){let c=0xffffffff;for(let i=0;i<a.length;i++)c=table[(c^a[i])&255]^(c>>>8);return (c^0xffffffff)>>>0;}
function word(a,i){return (a[i]|a[i+1]<<8|a[i+2]<<16|a[i+3]<<24)>>>0;}
const hashes=new Int32Array(65536);
function compress(a){
 const n=a.length, out=new Uint8Array(n*2+32);
 hashes.fill(-1);
 let p=0, anchor=0, i=0;
 function hash(pos){return Math.imul(word(a,pos),2654435761)>>>16;}
 function extra(v){while(v>=255){out[p++]=255;v-=255;}out[p++]=v;}
 while(i<=n-12){
  const h=hash(i), prev=hashes[h];hashes[h]=i;
  if(prev<0 || i-prev>65535 || word(a,prev)!==word(a,i)){i++;continue;}
  let len=4;
  while(i+len<n-5 && a[prev+len]===a[i+len])len++;
  const lit=i-anchor, m=len-4, token=p++;
  out[token]=(Math.min(lit,15)<<4)|Math.min(m,15);
  if(lit>=15)extra(lit-15);
  out.set(a.subarray(anchor,i),p);p+=lit;
  const off=i-prev;out[p++]=off&255;out[p++]=off>>>8;
  if(m>=15)extra(m-15);
  i+=len;anchor=i;
  if(i>=2 && i<=n-4)hashes[hash(i-2)]=i-2;
 }
 const lit=n-anchor;
 out[p++]=Math.min(lit,15)<<4;
 if(lit>=15)extra(lit-15);
 out.set(a.subarray(anchor),p);p+=lit;
 return out.slice(0,p);
}
async function gzipSample(f){
 if(typeof CompressionStream==='undefined')return {available:false};
 try{
  const sample=f.slice(0,Math.min(f.size,262144));
  const t=performance.now();
  const blob=await new Response(sample.stream().pipeThrough(new CompressionStream('gzip'))).blob();
  return {available:true,sample_bytes:sample.size,compressed_bytes:blob.size,ms:Math.round(performance.now()-t)};
 }catch(e){return {available:false,error:String(e)};}
}
async function prepare(f){
 const parts=[], start=performance.now();
 let compressed=0, raw=0, wire=0;
 for(let pos=0;pos<f.size;pos+=32768){
  const a=new Uint8Array(await f.slice(pos,pos+32768).arrayBuffer());
  const c=compress(a), use=c.length<a.length;
  const payload=use?c:a;
  const h=new ArrayBuffer(12), v=new DataView(h);
  v.setUint32(0,a.length,true);
  v.setUint32(4,(payload.length | (use?0:0x80000000))>>>0,true);
  v.setUint32(8,crc(a),true);
  parts.push(h,payload); wire+=12+payload.length;
  if(use)compressed++;else raw++;
  // Yield occasionally so the page remains responsive.
  if((pos/32768)%32===31)await new Promise(r=>setTimeout(r,0));
 }
 return {blob:new Blob(parts,{type:'application/octet-stream'}),wire,compressed,raw,ms:Math.round(performance.now()-start)};
}
function upload(url,body,label){
 return new Promise((resolve,reject)=>{
  const x=new XMLHttpRequest();let timer,finished=false,reason='Conexao interrompida.';
  function resetTimer(){
   clearTimeout(timer);
   timer=setTimeout(()=>{reason='Sem resposta do DS por 60 s. Confira o microSD antes de tentar novamente.';x.abort();},60000);
  }
  function done(error){
   if(finished)return;finished=true;clearTimeout(timer);
   if(error)reject(error);else resolve();
  }
  x.open('POST',url);x.setRequestHeader('Content-Type','application/octet-stream');
  x.upload.onprogress=e=>{
   resetTimer();
   if(e.lengthComputable){
    const percent=e.total?Math.min(100,Math.max(0,100*e.loaded/e.total)):100;
    bar.value=percent;msg.textContent=percent>=100?'Aguardando confirmacao do DS...':label+' '+Math.floor(percent)+'%';
   }
  };
  x.upload.onload=()=>{msg.textContent='Aguardando confirmacao do DS...';resetTimer();};
  x.onload=()=>done(x.status===201?null:Error(x.responseText||('Erro HTTP '+x.status)));
  x.onerror=()=>done(Error(reason));
  x.onabort=()=>done(Error(reason));
  resetTimer();x.send(body);
 });
}
btn.onclick=async function(){
 const f=file.files[0];if(!f||busy){if(!f)msg.textContent='Selecione um arquivo.';return;}
 busy=true;btn.disabled=file.disabled=smart.disabled=dest.disabled=true;bar.value=0;
 const other=[document.getElementById('test'),document.getElementById('reportBtn'),copy];
 other.forEach(el=>el.disabled=true);
 const entry={name:f.name,original_bytes:f.size,mode:'raw',wire_bytes:f.size};
 const start=performance.now();
 try{
  if(f.size>0xffffffff)throw Error('Arquivo excede o limite FAT.');
  msg.textContent='Verificando nome no microSD...';
  const name=await availableName(dest.value||f.name);
  dest.value=name;entry.saved_name=name;
  let body=f, url='/api/upload?name='+encodeURIComponent(name);
  if(smart.checked && f.size){
   msg.textContent='Analisando e compactando no celular...';
   const pack=await prepare(f);
   entry.lz4_prepare_ms=pack.ms;entry.lz4_candidate_bytes=pack.wire;
   entry.compressed_blocks=pack.compressed;entry.raw_blocks=pack.raw;
   if(pack.wire < f.size*0.97){
    body=pack.blob;url='/api/packed?name='+encodeURIComponent(name)+'&size='+f.size;
    entry.mode='lz4-blocks';entry.wire_bytes=pack.wire;
   }
   entry.gzip_sample=await gzipSample(f);
  }
  const sent=performance.now();
  await upload(url,body,entry.mode==='raw'?'Enviando':'Enviando LZ4');
  entry.upload_ms=Math.round(performance.now()-sent);
  entry.total_ms=Math.round(performance.now()-start);entry.result='ok';
  bar.value=100;msg.textContent='Arquivo salvo: '+name+' ('+entry.mode+').';
 }catch(e){entry.result=String(e);entry.total_ms=Math.round(performance.now()-start);msg.textContent=String(e);}
 finally{
  history.push(entry);if(history.length>20)history.shift();
  busy=false;btn.disabled=file.disabled=smart.disabled=dest.disabled=false;other.forEach(el=>el.disabled=false);
 }
};
copy.onclick=async function(){
 const box=document.getElementById('copyText');
 let server=null, error=null;
 try{
  const controller=new AbortController(), timer=setTimeout(()=>controller.abort(),5000);
  try{const r=await fetch('/api/diag',{cache:'no-store',signal:controller.signal});
   if(!r.ok)throw Error('HTTP '+r.status);server=await r.json();
  }finally{clearTimeout(timer);}
 }catch(e){error=String(e);}
 const text=JSON.stringify({format:'ds-file-transfer-report-v2',time:new Date().toISOString(),
  browser_uploads:history,browser_diagnostics:(window.dsDiagnosticHistory||[]).slice(-10),server_diagnostics:server,server_report_error:error},null,2);
 box.hidden=false;box.value=text;box.focus();box.select();
 let copied=false;
 try{if(navigator.clipboard && window.isSecureContext){await navigator.clipboard.writeText(text);copied=true;}}catch(_){}
 if(!copied){try{copied=document.execCommand('copy');}catch(_){}}
 report.textContent=copied?'Relatorio copiado.':'Selecione e copie o relatorio abaixo.';
};
window.dsUploadReady=true;btn.disabled=false;
})();
)JS";
