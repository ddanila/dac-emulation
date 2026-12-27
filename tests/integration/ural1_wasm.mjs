import {readFileSync} from "node:fs";
import {execFileSync} from "node:child_process";
import assert from "node:assert/strict";
const {instance:{exports:u}}=await WebAssembly.instantiate(readFileSync("build/ural1.wasm"));
u._initialize();
for(const path of process.argv.slice(2)){
  const tape=readFileSync(path);
  u.ural_boot();
  const data=new Uint8Array(u.memory.buffer,u.ural_buffer(),tape.length);
  data.set(tape);
  assert(u.ural_mount(0,data.length));
  data.fill(0);
  assert.equal(u.ural_mount(0,data.length),0);
  u.ural_action(1,0);
  const rows=execFileSync("build/ural1-run",[path,"--max-tacts","5000"],{encoding:"utf8",maxBuffer:5000000}).trim().split("\n").map(x=>JSON.parse(x));
  let drum=new Uint32Array(2048);
  for(const [index,row] of rows.entries()){
    if(index===4) { u.ural_action(3,0); u.ural_action(2,0); }
    const s=new Float64Array(u.memory.buffer,u.ural_action(6,0),41);
    for(const [i,key] of "pc command s r extra omega phi - f decoder device zone progress length".split(" ").entries())
      if(key!=="-") assert.equal(s[i],row[key],key+" at "+index);
    assert.equal(["none","skip","retry"][s[40]],row.idle);
    assert.equal(s[19],row.io.length?row.io[0][0]==="print"?1:2:0);
    if(s[19]) assert.equal(s[20],row.io[0][1]);
    for (const [a,v] of row.writes) drum[a]=v;
  }
  assert.equal(rows.at(-1).stop,"halt");
  const summary=JSON.parse(execFileSync("build/ural1-run",[path,"--max-tacts","5000","--summary","--elapsed"],{encoding:"utf8"}));
  assert.equal(new Float64Array(u.memory.buffer,u.ural_action(0,0),43)[42],summary.elapsed);
  assert.equal(u.ural_timing(1,0,1),0);
  assert.deepEqual(new Uint32Array(u.memory.buffer,u.ural_drum(),2048),drum);
  console.log(path,rows.length,"native and WASM tacts agree");
}
assert(process.argv.length>2);
