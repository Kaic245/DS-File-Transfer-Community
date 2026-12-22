'use strict';
(() => {
const words = {
 en:{runDiag:'Run diagnostics',diagRunning:'Testing network and storage…',diagDone:'Diagnostics complete.',backup:'Recovery backup',restore:'Restore backup',restorePrompt:'Restore this backup only if the original name is missing?',local:'Local workspace',eyebrow:'NINTENDO DS · LOCAL TRANSFER',title:'Send files to your DS',intro:'Choose files, select a folder, and transfer them over your local network.',connecting:'Connecting…',online:'DS connected',offline:'DS unavailable',destination:'Destination',newFolder:'New folder',refresh:'Refresh',files:'Files to send',choose:'Choose files',any:'Any file type · multiple selection',start:'Start transfer',cancel:'Cancel',history:'Recent activity',diagnostics:'Diagnostics',diagHelp:'Copy a report to share connection and transfer results.',copy:'Copy report',safety:'Use a trusted local network. Files are verified before being committed.',root:'Root',empty:'No files selected.',noFolders:'No folders here.',remove:'Remove',open:'Open',more:'Load more',space:'free',folderName:'Folder name',folderPrompt:'Enter a name for the new folder.',create:'Create',close:'Close',conflict:'File already exists',replace:'Replace',skip:'Skip',conflictMsg:'Replace this file? The existing file is kept until verification succeeds.',partial:'Incomplete file',delete:'Remove partial',deletePrompt:'Remove this incomplete file?',invalid:'Invalid name or path.',working:'Working…',hashing:'Checking file checksum…',sending:'Sending',verifying:'Waiting for DS verification…',saved:'Saved',skipped:'Skipped',failed:'Failed',cancelled:'Cancelled',done:'Transfer complete',noHistory:'No transfers yet.',copied:'Report copied.',copyManual:'Select and copy the report below.',error:'Request failed',nospace:'Not enough free space.',temporary:'A temporary or backup file already exists. Check the destination on the DS.',verifyfail:'Verification failed. The file was not committed.',cancelWarn:'Cancel the queue? A file already being verified may still finish.',yes:'Yes',no:'No',count:'files',folder:'Folder'},
 pt:{runDiag:'Executar diagnósticos',diagRunning:'Testando rede e armazenamento…',diagDone:'Diagnóstico concluído.',backup:'Backup de recuperação',restore:'Restaurar backup',restorePrompt:'Restaurar este backup somente se o nome original estiver livre?',local:'Área local',eyebrow:'NINTENDO DS · TRANSFERÊNCIA LOCAL',title:'Envie arquivos ao seu DS',intro:'Escolha arquivos, selecione uma pasta e transfira pela rede local.',connecting:'Conectando…',online:'DS conectado',offline:'DS indisponível',destination:'Destino',newFolder:'Nova pasta',refresh:'Atualizar',files:'Arquivos para envio',choose:'Escolher arquivos',any:'Qualquer formato · seleção múltipla',start:'Iniciar transferência',cancel:'Cancelar',history:'Atividade recente',diagnostics:'Diagnósticos',diagHelp:'Copie um relatório para compartilhar os resultados da conexão e transferência.',copy:'Copiar relatório',safety:'Use uma rede local confiável. Os arquivos são verificados antes de serem confirmados.',root:'Raiz',empty:'Nenhum arquivo selecionado.',noFolders:'Nenhuma pasta aqui.',remove:'Remover',open:'Abrir',more:'Carregar mais',space:'livres',folderName:'Nome da pasta',folderPrompt:'Informe o nome da nova pasta.',create:'Criar',close:'Fechar',conflict:'Arquivo já existe',replace:'Substituir',skip:'Pular',conflictMsg:'Substituir este arquivo? O arquivo anterior será preservado até a verificação terminar.',partial:'Arquivo incompleto',delete:'Remover parcial',deletePrompt:'Remover este arquivo incompleto?',invalid:'Nome ou caminho inválido.',working:'Processando…',hashing:'Calculando checksum…',sending:'Enviando',verifying:'Aguardando verificação no DS…',saved:'Salvo',skipped:'Pulado',failed:'Falhou',cancelled:'Cancelado',done:'Transferência concluída',noHistory:'Nenhuma transferência ainda.',copied:'Relatório copiado.',copyManual:'Selecione e copie o relatório abaixo.',error:'Falha na solicitação',nospace:'Espaço livre insuficiente.',temporary:'Existe um arquivo temporário ou backup. Verifique a pasta no DS.',verifyfail:'A verificação falhou. O arquivo não foi confirmado.',cancelWarn:'Cancelar a fila? Um arquivo já em verificação ainda pode terminar.',yes:'Sim',no:'Não',count:'arquivos',folder:'Pasta'}
};
const $=id=>document.getElementById(id);
let lang='en'; try{if(localStorage.getItem('dsft-language')==='pt')lang='pt';}catch(_){}
const t=k=>words[lang][k]||k;
let initialized=false, path='', entries=[], next=-1, queue=[], history=[], busy=false, cancelled=false, xhr=null, progress=0, current=-1;
const bytes=n=>n<1024?n+' B':n<1048576?(n/1024).toFixed(1)+' KiB':n<1073741824?(n/1048576).toFixed(1)+' MiB':(n/1073741824).toFixed(2)+' GiB';
function node(tag,text,cls){const e=document.createElement(tag);if(text!==undefined)e.textContent=text;if(cls)e.className=cls;return e;}
function button(text,fn,cls='outline'){const e=node('button',text,cls);e.type='button';e.onclick=fn;return e;}
function qs(p,n){return 'path='+encodeURIComponent(p)+'&name='+encodeURIComponent(n);}
async function request(url,method='GET'){
 const r=await fetch(url,{method,cache:'no-store',headers:method==='POST'?{'X-DSFT':'1'}:{}});
 if(!r.ok){let msg='';try{msg=await r.text();}catch(_){};const e=Error(msg);e.status=r.status;throw e;}
 return r;
}
function errorText(e){const s=String(e.message||e);return s.includes('insufficient_space')?t('nospace'):s.includes('temporary_file_exists')?t('temporary'):s.includes('verification_failed')?t('verifyfail'):t('error')+(e.status?' ('+e.status+')':'');}
function translate(){
 document.documentElement.lang=lang==='pt'?'pt-BR':'en';
 document.querySelectorAll('[data-i]').forEach(e=>e.textContent=t(e.dataset.i));
 $('language').textContent=lang==='en'?'Português':'English';
 renderFolders();renderQueue();renderHistory();setProgress(progress);
}
$('language').onclick=()=>{lang=lang==='en'?'pt':'en';try{localStorage.setItem('dsft-language',lang);}catch(_){}translate();};
function modal(title,message,options,input=false){
 return new Promise(resolve=>{
  const d=$('dialog'), field=$('dialogInput');$('dialogTitle').textContent=title;$('dialogMessage').textContent=message;
  field.hidden=!input;field.value='';field.placeholder=t('folderName');$('dialogActions').replaceChildren();
  let result=null;
  for(const [label,value] of options){
   $('dialogActions').append(button(t(label),()=>{
    if(input && value==='create' && !validName(field.value.trim())){$('dialogMessage').textContent=t('invalid');return;}
    result=value==='create'?field.value.trim():value;d.close();
   },value==='replace'||value==='create'?'primary':'outline'));
  }
  d.onclose=()=>resolve(result);d.showModal();if(input)field.focus();
 });
}
function validName(s){return !!s && new TextEncoder().encode(s).length<=100 && s!=='.' && s!=='..' && !/[\\/:*?"<>|\x00-\x1f]/.test(s) && !/[. ]$/.test(s);}
function setBusy(v){busy=v;$('input').disabled=v;$('start').disabled=v||!queue.length;$('cancel').disabled=!v;$('newFolder').disabled=v;$('refresh').disabled=v;$('runDiag').disabled=v;$('report').disabled=v;}
function renderFolders(){
 const crumbs=$('crumbs'), list=$('folders');crumbs.replaceChildren();list.replaceChildren();
 const parts=path?path.split('/'):[];crumbs.append(button(t('root'),()=>navigate('')));
 parts.forEach((p,i)=>{crumbs.append(node('span','/','muted'));crumbs.append(button(p,()=>navigate(parts.slice(0,i+1).join('/'))));});
 const dirs=entries.filter(e=>e.directory);
 if(!dirs.length && next<0)list.append(node('p',t('noFolders'),'muted'));
 for(const e of dirs)list.append(button('▸  '+e.name,()=>navigate(path?path+'/'+e.name:e.name),'folder'));
 for(const e of entries.filter(e=>e.partial)){
  const row=node('div',undefined,'item');row.append(node('span',t('partial')+' · '+e.name,'muted'));
  row.append(button(t('delete'),async()=>{if(busy)return;const yes=await modal(t('delete'),t('deletePrompt'),[['no',false],['yes',true]]);if(!yes)return;
   try{await request('/api/cleanup?'+qs(path,e.name),'POST');await navigate(path);}catch(err){notice(errorText(err));}}));list.append(row);
 }
 for(const e of entries.filter(e=>e.backup)){
  const row=node('div',undefined,'item');row.append(node('span',t('backup')+' · '+e.name,'muted'));
  row.append(button(t('restore'),async()=>{if(busy)return;const yes=await modal(t('restore'),t('restorePrompt'),[['no',false],['yes',true]]);if(!yes)return;
   try{await request('/api/restore?'+qs(path,e.name),'POST');await navigate(path);}catch(err){notice(errorText(err));}}));list.append(row);
 }
 if(next>=0)list.append(button(t('more'),()=>loadFolders(true)));
}
function notice(s){$('connection').textContent=s;}
async function loadFolders(append=false){
 const requested=path, offset=append?next:0;
 try{
  const r=await request('/api/files?path='+encodeURIComponent(requested)+'&offset='+offset);
  const data=await r.json();if(requested!==path)return;
  entries=append?entries.concat(data.entries):data.entries;next=data.next;renderFolders();
 }catch(e){notice(errorText(e));}
}
async function navigate(p){if(busy)return;path=p;entries=[];next=-1;renderFolders();await loadFolders();}
async function refresh(){
 try{const status=await (await request('/api/status')).json();if(!initialized){path=status.defaultPath||'';initialized=true;}notice(t('online'));}catch(_){notice(t('offline'));}
 try{const s=await (await request('/api/storage')).json();$('space').textContent=bytes(s.free)+' '+t('space');}catch(_){$('space').textContent='';}
 await loadFolders();
}
$('refresh').onclick=refresh;
$('newFolder').onclick=async()=>{
 const name=await modal(t('newFolder'),t('folderPrompt'),[['cancel',false],['create','create']],true);
 if(!name)return;
 try{await request('/api/mkdir?'+qs(path,name),'POST');await refresh();}catch(e){notice(errorText(e));}
};
function renderQueue(){
 const box=$('queue');box.replaceChildren();
 if(!queue.length)box.append(node('p',t('empty'),'muted'));
 queue.forEach((f,i)=>{
  const row=node('div',undefined,'item'), info=node('div');info.append(node('strong',f.name),node('small',bytes(f.size)));
  row.append(info);if(!busy)row.append(button(t('remove'),()=>{queue.splice(i,1);renderQueue();setBusy(false);}));box.append(row);
 });
}
function renderHistory(){
 const box=$('history');box.replaceChildren();
 if(!history.length)box.append(node('p',t('noHistory'),'muted'));
 else {box.className='historylist';for(const h of history.slice().reverse()){
  const row=node('div',undefined,'item');const info=node('div');info.append(node('strong',h.name));if(h.detail)info.append(node('small',h.detail,'bad'));row.append(info,node('span',t(h.result),h.result==='saved'?'good':'bad'));box.append(row);
 }}
}
$('input').onchange=()=>{queue.push(...Array.from($('input').files));$('input').value='';renderQueue();setBusy(false);};
function setProgress(n,label=''){
 progress=Math.max(0,Math.min(100,n));$('bar').style.width=progress+'%';
 $('progressText').textContent=label?label+' · '+Math.floor(progress)+'%':Math.floor(progress)+'%';
}
const table=new Uint32Array(256);
for(let i=0;i<256;i++){let c=i;for(let j=0;j<8;j++)c=(c>>>1)^((c&1)?0xedb88320:0);table[i]=c>>>0;}
async function checksum(file){
 let c=0xffffffff;
 for(let p=0;p<file.size;p+=1048576){
  if(cancelled)throw Error('cancelled');
  const a=new Uint8Array(await file.slice(p,p+1048576).arrayBuffer());
  for(let i=0;i<a.length;i++)c=table[(c^a[i])&255]^(c>>>8);
  await new Promise(r=>setTimeout(r,0));
 }
 return ((c^0xffffffff)>>>0).toString(16).padStart(8,'0');
}
function send(file,sum,replace,index,count){
 return new Promise((resolve,reject)=>{
  xhr=new XMLHttpRequest();const x=xhr;
  x.open('POST','/api/upload?'+qs(path,file.name)+'&replace='+(replace?'1':'0')+'&crc='+sum);
  x.setRequestHeader('Content-Type','application/octet-stream');x.setRequestHeader('X-DSFT','1');
  x.upload.onprogress=e=>{if(e.lengthComputable)setProgress(100*(index+(e.total?e.loaded/e.total:1))/count,t('sending')+' '+file.name);};
  x.upload.onload=()=>setProgress(100*(index+1)/count,t('verifying'));
  x.onload=()=>{xhr=null;if(x.status===201)resolve();else{const e=Error(x.responseText);e.status=x.status;reject(e);}};
  x.onerror=()=>{xhr=null;reject(Error('network'));};x.onabort=()=>{xhr=null;reject(Error('cancelled'));};
  x.send(file);
 });
}
$('start').onclick=async()=>{
 if(busy||!queue.length)return;
 cancelled=false;setBusy(true);renderQueue();const batch=queue.slice(), pending=[];
 for(current=0;current<batch.length;current++){
  const f=batch[current];if(cancelled){pending.push(...batch.slice(current));break;}
  try{
   if(!validName(f.name)||new TextEncoder().encode(f.name).length>95||f.size>0xffffffff)throw Error('invalid');
   const check=await (await request('/api/exists?'+qs(path,f.name))).json();let replace=false;
   if(check.exists){
    if(check.directory)throw Error('directory');
    const answer=await modal(t('conflict')+' · '+f.name,t('conflictMsg'),[['cancel',null],['skip','skip'],['replace','replace']]);
    if(answer==='skip'){history.push({name:f.name,result:'skipped'});renderHistory();continue;}
    if(answer!=='replace'){cancelled=true;pending.push(...batch.slice(current));break;}
    replace=true;
   }
   setProgress(100*current/batch.length,t('hashing'));
   const sum=await checksum(f);if(cancelled)throw Error('cancelled');
   await send(f,sum,replace,current,batch.length);history.push({name:f.name,result:'saved'});
  }catch(e){
   if(cancelled){history.push({name:f.name,result:'cancelled'});pending.push(...batch.slice(current+1));break;}
   history.push({name:f.name,result:'failed',detail:errorText(e)});notice(errorText(e));pending.push(f);
  }
  renderHistory();
 }
 queue=pending;setProgress(cancelled?100*current/batch.length:100,cancelled?t('cancelled'):t('done'));
 setBusy(false);renderQueue();renderHistory();await refresh();
};
$('cancel').onclick=async()=>{
 const yes=await modal(t('cancel'),t('cancelWarn'),[['no',false],['yes',true]]);
 if(yes){cancelled=true;if(xhr)xhr.abort();}
};
$('runDiag').onclick=async()=>{
 if(busy)return;
 setBusy(true);$('cancel').disabled=true;$('diagOutput').textContent=t('diagRunning');
 const controller=new AbortController(), timer=setTimeout(()=>controller.abort(),180000);
 try{
  const headers={'X-DSFT':'1'};
  for(const [url,body] of [['/api/bench/network',new Uint8Array(1048576)],['/api/bench/storage',new Uint8Array(0)]]){
   const r=await fetch(url,{method:'POST',headers,body,signal:controller.signal});
   if(!r.ok)throw Error('HTTP '+r.status);await r.text();
  }
  const result=await (await request('/api/diag')).json();
  $('diagOutput').textContent=t('diagDone')+String.fromCharCode(10)+JSON.stringify(result,null,2);
 }catch(e){$('diagOutput').textContent=errorText(e);}
 finally{clearTimeout(timer);setBusy(false);}
};
$('report').onclick=async()=>{
 const box=$('reportText');let server=null,error=null;
 try{server=await (await request('/api/diag')).json();}catch(e){error=errorText(e);}
 const data=JSON.stringify({version:'0.1.0',time:new Date().toISOString(),history,server,error},null,2);
 box.hidden=false;box.value=data;box.select();let copied=false;
 try{if(navigator.clipboard&&isSecureContext){await navigator.clipboard.writeText(data);copied=true;}}catch(_){}
 if(!copied){try{copied=document.execCommand('copy');}catch(_){}}
 notice(copied?t('copied'):t('copyManual'));
};
translate();setBusy(false);refresh();
})();
