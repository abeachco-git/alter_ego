'use strict';
// Run as a local JS action to obtain the hosted artifact context. Reuse the
// official, version-pinned upload-artifact executable, not its private API.
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const {spawn, spawnSync} = require('node:child_process');
const sha = bytes => crypto.createHash('sha256').update(bytes).digest('hex');
const number = n => String(n).padStart(8,'0');
const read = p => fs.readFileSync(p);
function ensure(ok, why) { if (!ok) throw Error(why); }
function writeAtomic(p, value) {
  fs.writeFileSync(p+'.tmp', JSON.stringify(value), {flag:'wx'});
  fs.renameSync(p+'.tmp',p);
}
function rangeSnapshot(journal, target, start, end, previous, base, run) {
  ensure(Number.isSafeInteger(start)&&Number.isSafeInteger(end)&&start>=0&&end>start&&end<=4096,'Invalid checkpoint range');
  fs.mkdirSync(target);
  const header=read(path.join(journal,'header.json'));
  fs.writeFileSync(path.join(target,'header.json'),header);
  const records=[];
  for(let i=start;i<end;++i){
    const name=number(i),source=path.join(journal,'pages',name);
    const body=read(path.join(source,'record.json'));
    const digest=read(path.join(source,'record.sha256')).toString();
    ensure(body.length<=5*1024*1024&&sha(body)===digest,'Invalid local checkpoint digest');
    const dest=path.join(target,'pages',name);
    fs.mkdirSync(dest,{recursive:true});
    fs.writeFileSync(path.join(dest,'record.json'),body);
    fs.writeFileSync(path.join(dest,'record.sha256'),digest);
    records.push(digest);
  }
  const manifest={format:1,run,base,start,end,previous,header_sha256:sha(header),records};
  const bytes=Buffer.from(JSON.stringify(manifest));
  fs.writeFileSync(path.join(target,'checkpoint.json'),bytes);
  fs.writeFileSync(path.join(target,'checkpoint.sha256'),sha(bytes));
  return sha(bytes);
}
module.exports={rangeSnapshot};
async function main(){
  const root=process.env.GITHUB_WORKSPACE;
  ensure(root&&process.env.ACTIONS_RUNTIME_TOKEN,'Missing hosted artifact context');
  const journal=path.join(root,'build/wiki-journal');
  const control=path.join(root,'build/wiki-checkpoint-control');
  const snapshots=path.join(root,'build/wiki-checkpoint-snapshots');
  const uploader=path.join(root,'build/wiki-checkpoint-uploader/dist/upload/index.js');
  const base=process.env.AE_WIKI_CHECKPOINT_BASE;
  ensure(base&&/^[a-zA-Z0-9:_-]+$/.test(base),'Missing pinned checkpoint baseline');
  ensure(fs.existsSync(uploader),'Missing official artifact uploader');
  fs.mkdirSync(control);fs.mkdirSync(snapshots);
  const prior=fs.existsSync(journal)?fs.readdirSync(path.join(journal,'pages')).filter(x=>/^\d{8}$/.test(x)):[];
  let saved=prior.length, previous=null;
  const run=process.env.GITHUB_RUN_ID+'-'+process.env.GITHUB_RUN_ATTEMPT;
  const env={...process.env,AE_WIKI_CHECKPOINT_DIR:control};
  for(const key of Object.keys(env))if(key.startsWith('ACTIONS_')||key==='GH_TOKEN'||key==='GITHUB_TOKEN')delete env[key];
  const cycle=process.env.AE_WIKI_PRODUCTION_CYCLE==='true';
  const command=cycle?(fs.existsSync(journal)?'--resume-wiki-cycle':'--capture-wiki-cycle'):
    process.env.AE_WIKI_VENDOR_G_REPAIR==='true'?'--repair-wiki-vendor-gap':
    process.env.AE_WIKI_CASE_REPAIR==='true'?'--repair-wiki-reference':
    process.env.AE_WIKI_RESUME==='true'?'--resume-wiki-reference':'--capture-wiki-reference';
  const logs=fs.openSync(path.join(root,'build/multi-logs/requests.log'),'a');
  const collector=spawn(path.join(root,'build/wiki-http/ae_wiki_seed'),[command,path.join(root,'build/prior-observations.json'),journal],{cwd:root,env,stdio:['ignore','pipe','pipe']});
  for(const stream of [collector.stdout,collector.stderr])stream.on('data',b=>{process.stdout.write(b);fs.writeSync(logs,b);});
  let exit=null;
  collector.on('error',()=>{exit=1;});
  collector.on('close',code=>{exit=code===null?1:code;});
  const req=path.join(control,'request.json'),ack=path.join(control,'ack.json');
  let failed=false;
  try{
    while(exit===null){
      if(fs.existsSync(req)){
        let request;
        try{
          request=JSON.parse(read(req));
          ensure(request.start===saved,'Checkpoint chain is not contiguous');
          const prefix=cycle?'Wiki-Cycle-'+base+'-range-':'Wiki-Checkpoint-';
          const name=prefix+run+'-'+number(request.start)+'-'+number(request.end);
          const target=path.join(snapshots,name);
          const digest=rangeSnapshot(journal,target,request.start,request.end,previous,base,run);
          const output=path.join(control,'uploader-output');
          fs.writeFileSync(output,'');
          const uploadEnv={...process.env,GITHUB_OUTPUT:output,
            INPUT_NAME:name,INPUT_PATH:target,'INPUT_IF-NO-FILES-FOUND':'error',
            'INPUT_RETENTION-DAYS':cycle?'90':'30','INPUT_COMPRESSION-LEVEL':'6',INPUT_OVERWRITE:'false',
            'INPUT_INCLUDE-HIDDEN-FILES':'false',INPUT_ARCHIVE:'true'};
          delete uploadEnv.AE_WIKI_BOT_USERNAME;delete uploadEnv.AE_WIKI_BOT_PASSWORD;
          const result=spawnSync(process.execPath,[uploader],{env:uploadEnv,cwd:root,stdio:'inherit',timeout:180000,killSignal:'SIGKILL'});
          ensure(!result.error&&result.status===0,'Artifact upload failed');
          const outputs=read(output).toString();
          const getOutput=key=>{
            const m=outputs.match(new RegExp('^'+key+'<<([^\\r\\n]+)\\r?\\n([^\\r\\n]+)\\r?\\n\\1(?:\\r?\\n|$)','m'));
            return m?m[2]:outputs.split(/\r?\n/).find(x=>x.startsWith(key+'='))?.slice(key.length+1);
          };
          const id=getOutput('artifact-id'),artifactDigest=getOutput('artifact-digest');
          ensure(/^\d+$/.test(id||'')&&/^(sha256:)?[a-f0-9]{64}$/i.test(artifactDigest||''),'Missing confirmed artifact ID/digest');
          fs.unlinkSync(req);
          writeAtomic(ack,{...request,ok:true,artifact_id:id,digest:artifactDigest});
          saved=request.end;previous=digest;
          fs.rmSync(target,{recursive:true});
          console.log('Wiki remote checkpoint uploaded: '+name+' artifact '+id);
        }catch(error){
          failed=true;
          console.error('Wiki remote checkpoint failed: '+error.message);
          if(fs.existsSync(req))fs.unlinkSync(req);
          if(request&&Number.isSafeInteger(request.start)&&Number.isSafeInteger(request.end))
            writeAtomic(ack,{start:request.start,end:request.end,ok:false});
          else collector.kill('SIGTERM');
        }
      }
      await new Promise(resolve=>setTimeout(resolve,100));
    }
  }finally{fs.closeSync(logs);}
  fs.writeFileSync(path.join(root,'build/multi-logs/collector-exit.txt'),String(exit)+'\n');
  if(failed||!(cycle?[0,3,5]:[0,3]).includes(exit))process.exitCode=1;
  else if(cycle&&exit===5)console.log('::warning::Wiki acquisition requires operator review; retain the checkpoint.');
  else if(exit===3)console.log('::warning::Collection suspended or reached a session resource limit; preserve its exact checkpoints.');
}
if(require.main===module)main().catch(e=>{console.error('Wiki checkpoint supervisor: '+e.message);process.exitCode=1;});
