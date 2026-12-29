"use strict";
const by=id=>document.getElementById(id), elem=(tag,cls,txt)=>{let x=document.createElement(tag);if(cls)x.className=cls;if(txt!==undefined)x.textContent=txt;return x;};
const names={ranking:"Greedy and age-weighted disagreement",wear:"Synthetic wear threshold", "live-retained":"Live pages remain"};
function render(f,i){
  const s=f.states[i];by("event").textContent=i?"Step "+i+": "+f.events[i-1]:"Step 0: empty virtual blocks";
  by("geometry").textContent=s.blocks.length+" blocks × "+s.pages_per_block+" pages · wear threshold "+s.threshold;
  by("blocks").replaceChildren();
  for(const b of s.blocks){const el=elem("article","block"),cells=elem("div","cells");
    el.dataset.block=b.id;el.append(elem("strong","","Block "+b.id),elem("p","meta","Valid "+b.valid+" · Invalid "+b.invalid+" · Free "+b.free+" · Age "+b.age+" · Erases "+b.erases));
    for(const [name,n,mark] of [["valid",b.valid,"V"],["invalid",b.invalid,"I"],["free",b.free,"F"]])for(let j=0;j<n;j++){const cell=elem("span","cell "+name,mark);cells.append(cell);}
    el.append(cells);by("blocks").append(el);
  }
  by("ranks").replaceChildren();
  for(const [key,title] of [["greedy","Greedy"],["cost_benefit","Cost-benefit"],["cat","CAT alias"]]){
    const row=elem("div","");row.dataset.rank=key;row.append(elem("span","",title),elem("strong","","Block "+s.ranking[key]));by("ranks").append(row);}
  by("rankingNote").textContent=s.ranking.has_invalid_pages?"Invalid pages exist. A ranking does not authorize reclamation.":"No invalid pages. The displayed legacy fallback is not an eligible victim.";
  by("wear").replaceChildren();for(const [key,label] of [["min","Minimum"],["max","Maximum"],["delta","Delta"],["cold_candidate","Cold candidate"],["needs_rebalance","Rebalance threshold met"]]){
    const v=elem("dd","",String(s.wear[key]));v.dataset.key=key;by("wear").append(elem("dt","",label),v);}
  Array.from(by("steps").children).forEach((b,j)=>b.setAttribute("aria-pressed",String(i===j)));
}
function choose(f){by("steps").replaceChildren();f.states.forEach((_,i)=>{let b=elem("button","",String(i));b.type="button";b.setAttribute("aria-label","Step "+i);b.onclick=()=>render(f,i);by("steps").append(b)});render(f,0);}
fetch("capture.json").then(r=>{if(!r.ok)throw Error();return r.json()}).then(d=>{
 if(d.schema!=="talweg-pages-v1")throw Error();
 by("source").textContent="Native source "+d.source.slice(0,12)+" · "+d.fixtures.reduce((n,f)=>n+f.states.length,0)+" checked states";
 for(const f of d.fixtures){const o=elem("option","",names[f.id]);o.value=f.id;by("scenario").append(o);}
 by("scenario").onchange=()=>choose(d.fixtures.find(f=>f.id===by("scenario").value));choose(d.fixtures[0]);
}).catch(()=>{by("source").textContent="Native output unavailable. Refresh to retry.";by("scenario").disabled=true;});
