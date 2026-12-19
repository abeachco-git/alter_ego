// Offline independent geometry reference; no packages or network required.
// Node >= 22.13 with node:module.stripTypeScriptTypes. Upstream bytes are verified
// before erasing type-only imports and translating to executable JavaScript.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {stripTypeScriptTypes} from 'node:module';
const dir=new URL('../tests/fixtures/gridstack-v12.4.2/',import.meta.url);
function load(name,expected) {
  const bytes=readFileSync(new URL(name,dir));
  assert.equal(createHash('sha1').update('blob '+bytes.length+'\0').update(bytes).digest('hex'),expected,name);
  return bytes.toString('utf8');
}
function moduleURL(code) {return 'data:text/javascript;base64,'+Buffer.from(stripTypeScriptTypes(code,{mode:'transform'})).toString('base64');}
function removeTypeImport(code) {
  const line=/^import \{[^\n]+\} from '\.\/types';\r?$/m;
  assert.match(code,line);
  return code.replace(line,'');
}
const utils=moduleURL(removeTypeImport(load('utils.ts','445d31a16922385eb5a4334a55735090304f004f')));
let engine=removeTypeImport(load('gridstack-engine.ts','b984e76029633182335da4c2cdf372f7f02746f6'));
assert.match(engine,/import \{ Utils \} from '\.\/utils';/);
engine=engine.replace("import { Utils } from './utils';","import { Utils } from '"+utils+"';");
const {GridStackEngine}=await import(moduleURL(engine));
function create(columns,rows,float=false) {
  const e=new GridStackEngine({column:columns,float});
  e.nodes=rows.map(([id,x,y,w,h,locked])=>e.prepareNode({id:String(id),x,y,w,h,locked:!!locked}));
  return e;
}
const n=(e,id)=>e.nodes.find(p=>p.id===String(id));
const rect=p=>[p.x,p.y,p.w,p.h];
let checks=0;
function expect(label,actual,expected) {
  assert.deepEqual(actual,expected,label);
  ++checks;
  console.log(label+': '+JSON.stringify(actual));
}
let e=create(12,[[1,0,5,1,1],[2,0,1,1,1]]);
e._packNodes();
expect('upstream reverse pack',[rect(n(e,1)),rect(n(e,2))],[[0,1,1,1],[0,0,1,1]]);
e=create(12,[[1,0,1,1,1,true],[2,0,5,1,1]]);
e._packNodes();
expect('upstream locked pack',[rect(n(e,1)),rect(n(e,2))],[[0,1,1,1],[0,2,1,1]]);
for(const columns of [12,24]) {
  e=create(columns,[[1,0,0,columns/2,1],[2,columns/2,0,columns/2,1]]);
  e.column=1;e.columnChanged(columns,1);
  expect(columns+' to 1',[rect(n(e,1)),rect(n(e,2))],[[0,0,1,1],[0,1,1,1]]);
  e.column=columns;e.columnChanged(1,columns);
  expect('1 to '+columns,[rect(n(e,1)),rect(n(e,2))],[[0,0,columns/2,1],[columns/2,0,columns/2,1]]);
}
e=create(12,[]);
expect('bounds move',rect(e.prepareNode({x:4,y:0,w:10,h:1},false)),[2,0,10,1]);
expect('bounds resize',rect(e.prepareNode({x:4,y:0,w:10,h:1},true)),[4,0,8,1]);
e=create(4,[[1,0,0,2,4],[2,2,0,2,2]]);
let free={w:2,h:2};assert(e.findEmptyPosition(free));
expect('first fit gap',rect(free),[2,2,2,2]);
e=create(4,[[1,0,0,2,2],[2,2,0,2,2],[3,2,2,2,2],[4,0,4,2,1]]);
assert(e.swap(n(e,1),n(e,2)));
expect('equal swap',[rect(n(e,1)),rect(n(e,2))],[[2,0,2,2],[0,0,2,2]]);
e=create(4,[[1,0,0,2,1],[2,0,1,2,3],[3,2,0,2,8]]);
assert(e.swap(n(e,1),n(e,2)));
expect('unequal vertical swap',[rect(n(e,1)),rect(n(e,2)),rect(n(e,3))],[[0,3,2,1],[0,0,2,3],[2,0,2,8]]);
// Float=true and pack=false exercise upstream actual-area collision propagation
// without its browser-dependent drag coverage or automatic global top gravity.
e=create(4,[[1,0,0,2,2],[2,2,0,2,2],[3,2,2,2,2],[4,0,4,2,1]],true);
assert(e.moveNode(n(e,1),{x:2,y:1,pack:false}));
expect('cascade',[1,2,3,4].map(id=>rect(n(e,id))),[[2,1,2,2],[2,3,2,2],[2,5,2,2],[0,4,2,1]]);
e=create(4,[[1,0,0,2,2],[2,2,0,2,2],[3,2,2,2,2]],true);
assert(e.moveNode(n(e,1),{x:0,y:0,w:3,h:2,pack:false}));
expect('resize cascade',[1,2,3].map(id=>rect(n(e,id))),[[0,0,3,2],[2,2,2,2],[2,4,2,2]]);
e=create(12,[[0,0,1,12,1,true]]);
e.addNode({id:'1',x:1,y:0,w:2,h:3});
expect('insert around locked',[rect(n(e,0)),rect(n(e,1))],[[0,1,12,1],[1,2,2,3]]);
// Shrink with top gravity, with no unrelated intentional gaps in the
// comparable fixture. Native local reclaim deliberately preserves such gaps.
e=create(4,[[1,0,0,2,4],[2,0,4,4,2],[3,2,6,2,2]]);
assert(e.moveNode(n(e,1),{h:1,pack:true}));
expect('height shrink bridge',[1,2,3].map(id=>rect(n(e,id))),[[0,0,2,1],[0,1,4,2],[2,3,2,2]]);
e=create(4,[[1,0,0,4,4],[2,0,4,2,2],[3,2,4,2,2]]);
assert(e.moveNode(n(e,1),{w:2,pack:true}));
expect('width shrink vacated columns',[1,2,3].map(id=>rect(n(e,id))),[[0,0,2,4],[0,4,2,2],[2,0,2,2]]);
e=create(4,[[1,0,0,2,4],[2,0,4,2,2,true],[3,0,6,2,2]]);
assert(e.moveNode(n(e,1),{h:1,pack:true}));
expect('shrink before locked barrier',[1,2,3].map(id=>rect(n(e,id))),[[0,0,2,1],[0,4,2,2],[0,6,2,2]]);
console.log('Upstream reference checks: '+checks+' passed; native equivalents in presentation.dashboard_grid.');
