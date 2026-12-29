import assert from "node:assert/strict";import fs from "node:fs";import {chromium} from "playwright";
const d=JSON.parse(fs.readFileSync(process.argv[2],"utf8")),url=process.argv[3],browser=await chromium.launch({headless:true});
try{for(const viewport of [{width:1280,height:720},{width:375,height:812}]){
 const p=await browser.newPage({viewport});let errors=[];p.on("pageerror",e=>errors.push(String(e)));await p.goto(url);await p.locator("#scenario option").first().waitFor({state:"attached"});
 assert.deepEqual(await p.locator("#scenario option").evaluateAll(es=>es.map(e=>e.value)),d.fixtures.map(f=>f.id));
 for(const f of d.fixtures){await p.locator("#scenario").selectOption(f.id);assert.equal(await p.locator("#steps button").count(),f.states.length);
 for(const [i,s] of f.states.entries()){
  await p.getByRole("button",{name:"Step "+i,exact:true}).click();
  assert.equal(await p.locator("#event").textContent(),i?"Step "+i+": "+f.events[i-1]:"Step 0: empty virtual blocks");
  assert.equal(await p.locator("#geometry").textContent(),s.blocks.length+" blocks × "+s.pages_per_block+" pages · wear threshold "+s.threshold);
  assert.deepEqual(await p.locator(".block").evaluateAll(es=>es.map(e=>[e.dataset.block,e.querySelector(".meta").textContent,e.querySelectorAll(".cell.valid").length,e.querySelectorAll(".cell.invalid").length,e.querySelectorAll(".cell.free").length])),s.blocks.map(b=>[String(b.id),"Valid "+b.valid+" · Invalid "+b.invalid+" · Free "+b.free+" · Age "+b.age+" · Erases "+b.erases,b.valid,b.invalid,b.free]));
  assert.deepEqual(await p.locator("#ranks [data-rank]").evaluateAll(es=>es.map(e=>[e.dataset.rank,e.querySelector("strong").textContent])),["greedy","cost_benefit","cat"].map(k=>[k,"Block "+s.ranking[k]]));
  assert.deepEqual(await p.locator("#wear dd").evaluateAll(es=>es.map(e=>[e.dataset.key,e.textContent])),["min","max","delta","cold_candidate","needs_rebalance"].map(k=>[k,String(s.wear[k])]));
  assert.match(await p.locator("#rankingNote").textContent(),s.ranking.has_invalid_pages?/Invalid pages exist/:/No invalid pages/);
  assert.equal(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),true);
 }}assert.deepEqual(errors,[]);await p.close();
}}finally{await browser.close()}
console.log("Talweg: 24 native states per two viewports, all occupancies, rankings and wear reviewed");
