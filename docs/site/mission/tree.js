// 由系統工程組的 產生手冊站頁.py 產生，不要直接改。ROOT：畫面放的地方；M：data/mission.json；IMG：火箭圖；REL：列出相關項目；MARK：選了哪種狀況
const OUT=[['沒發射','取消或沒點火','--amber','--ambers'],['危險','高速墜落、飛出安全區','--red','--reds'],['任務失敗','沒有危險，但沉了或摔壞','--amber','--ambers'],['部分成功','高度不夠或缺資料','--pri','--tint'],['完全成功','撈回，資料都完整','--green','--greens']];
const N=[['top','最高點','約 3 公里',0,1],['m','主飛控','自己判斷',1,0],['b','備援飛控','自己判斷',1,2],['c1','CO₂ 第一組','推開艙體',2,0],['c2','CO₂ 第二組','推開艙體',2,2],['cab','艙體打開','',3,1],['dr','阻力傘','先減速',4,1],['fa','熔斷器 A','離地 300 m',5,0],['fb','熔斷器 B','離地 300 m',5,2],['main','主傘','燒斷細繩後',6,1],['sea','落海','',7,1]];
const E=[['top','m'],['top','b'],['m','c1'],['b','c2'],['c1','cab'],['c2','cab'],['cab','dr'],['dr','fa'],['dr','fb'],['fa','main'],['fb','main'],['main','sea']];
const PRE=[['全部正常',[]],['主飛控斷電',['m']],['兩台飛控都壞',['m','b']],['CO₂ 第一組沒放氣',['c1']],['艙體沒打開',['cab']],['阻力傘沒張好',['dr']],['熔斷器壞一套',['fa']],['熔斷器兩套都壞',['fa','fb']]];
const $=s=>ROOT.querySelector(s);let bad=new Set();
function sim(B=bad){const k=x=>!B.has(x),s={top:1,m:k('m'),b:k('b')};s.c1=s.m&&k('c1');s.c2=s.b&&k('c2');s.cab=(s.c1||s.c2)&&k('cab');s.dr=s.cab&&k('dr');s.fa=s.cab&&k('fa');s.fb=s.cab&&k('fb');
  s.main=s.cab&&(s.fa||s.fb)&&k('main');s.sea=1;
  const o=!s.cab?[1]:!s.dr?(s.main?[1,2]:[1]):!s.main?[2]:[4];return{s,o}}
const CASE=(s)=>!s.m&&!s.b?'兩台飛控都壞':!s.cab?'艙體沒打開':!s.dr?(s.main?'阻力傘沒張好':'艙體沒打開'):!s.main?'熔斷器兩套都壞':s.m?'全部正常':'主飛控斷電';

/*狀況*/
const ST=[['組裝',[1],[['發動機沒鎖好',1,4,'點火後推力把發動機推歪或推出去，火箭在上升時解體。'],['滑塊裝反',1,4,'滑塊讓火箭沿著發射架走。裝反了，離開發射架時會歪掉。'],['尾翼沒黏牢',1,4,'上升時速度很快，尾翼鬆脫，火箭就飛不直。'],['傘打包錯',1,5,'地面上看不出來，到最高點要開傘時才發現傘張不開。'],['浮力材料不夠',2,7,'前面都順利，落海後卻慢慢沉下去。'],['酬載進水',3,8,'火箭撈回來了，但酬載的資料讀不出來。']]],
['檢查',[0],[['太重',0,,'超過規定的重量，調不好就不能發射。'],['重心太後面',0,,'重心太靠近尾端，火箭會飛不穩，調不好就不發射。'],['GPS 收不到訊號',0,,'沒有定位，落海後會找不到，所以不上架。']]],
['上架',[0,1],[['飛控自檢沒過',0,,'時間內排除不了，就不發射。'],['風太大',0,,'等風變小。一直等不到，就不發射。'],['在地面誤動作',1,,'人還在火箭旁邊，機構就動了。這是上架時最要避免的事。']]],
['發射',[0],[['沒點火，最後一輪也不行',0,,'先排到最後一輪再試。還是不行，就改回安全狀態、下架。']]],
['上升',[1,3],[['箭身提早分開',1,,'還在高速上升就分開，火箭會解體。'],['傘提早打開',1,,'速度太快，傘和連接的地方撐不住。'],['高度不到 3,000 m',3,,'傘照樣打開、安全落海，只是沒有達到目標高度。']]],
['開傘',[1,2],null],
['落海',[1,2],[['落在安全區外',1,,'傘開了，但是被風吹得太遠。'],['落水太快',2,,'沒有危險，但是火箭可能摔壞。']]],
['撈回',[2],[['沉下去',2,,'撈不回來，只剩飛行中傳回地面站的資料。'],['找不到',2,,'海上看不到，也收不到位置。']]],
['讀資料',[3,4],[['飛控記憶卡壞掉',3,,'少了一台飛控的完整記錄，還有另一台的。'],['酬載訊號看不出來',3,,'飛行資料都在，但是酬載的結果不能用。'],['全部順利',4,,'撈回火箭，飛行和酬載的資料都完整。']]]];
const FLOW=[[['裝發動機','鎖緊、裝滑塊',[0,1]],['裝尾翼','黏牢',[2]],['裝傘','摺傘、放進艙體',[3]],['裝酬載','防水、浮力材料',[5,4]]],
[['秤重','看有沒有超過',[0]],['量重心','飛得穩不穩',[1]],['開 GPS','落海後找得到',[2]]],
[['放上發射架','人還在旁邊',[2]],['飛控自檢','兩台都要過',[0]],['看風','風小才發射',[1]]],
[['按下發射','點火就起飛',[]],['等最後一輪','沒點火才走，聽大會指示',[],1],['最後一輪再試','還是可能點火',[0],1],['下架','改回安全狀態',[],1]],
[['加速','速度最快',[0,1]],['滑到最高點','發動機燒完',[2]]],
[],
[['傘帶著飄','看風',[0]],['落水','速度要夠慢',[1]]],
[['浮在海上','等船來',[0]],['定位','找到火箭',[1]],['撈起來','',[]]],
[['讀飛控記憶卡','兩台各一張',[0]],['讀酬載資料','',[1]],['比對','跟模擬比',[2]]]];
function story(s,o){const t=[];
  if(!s.m&&!s.b)t.push('兩台飛控都壞了，沒有人下令放 CO₂。');else if(!s.m)t.push('主飛控壞了。備援飛控自己判斷，下令放第二組 CO₂。');else if(!s.b)t.push('備援飛控壞了。主飛控下令放第一組 CO₂。');else t.push('兩台飛控各自判斷，同時下令放兩組 CO₂。');
  if((s.m&&!s.c1)||(s.b&&!s.c2))t.push(s.c1||s.c2?'有一組 CO₂ 沒放出來，由剩下那一組推開艙體。':'CO₂ 沒有放出來。');
  if(!s.cab){t.push('艙體沒打開，兩頂傘都留在裡面。','火箭高速落海。');return t}
  if(!s.dr)t.push('艙體開了，但阻力傘沒張好，下降太快。',s.main?'熔斷器發現沒有減速，提早燒斷細繩，讓主傘出來。':'主傘也沒有出來。');
  else t.push('阻力傘打開，先減速。',s.main?(s.fa&&s.fb?'離地 300 m，細繩燒斷，主傘打開。':'一套熔斷器壞了，另一套燒斷細繩，主傘打開。'):'主傘沒有出來，只靠阻力傘，落海會比較快。');
  if(o[0]===4)t.push('安全落海，等船來撈。');return t}
const DESC={},NOTE=()=>'';/*狀況完*/
const GOT=M.curves,STA=M.station;
// ---- 一趟飛行 ----
const Fly=(root=>{
const GROUP=[['組裝',[0]],['發射前',[1,2,3]],['上升',[4]],['開傘',[5]],['落海以後',[6,7,8]]];
// 橫軸終點是最久的那次飛行；T300 是只剩阻力傘時降到 300 m、主傘該開的時間
const TEND=Math.max(...Object.values(GOT).map(c=>c.alt.length-1)),T300=GOT['熔斷器兩套都壞'].alt.findIndex((a,t)=>t>28&&a<=300);
// 每種狀況：名稱、按鈕放哪一步、在哪一步出事、結局、說明、用哪條曲線、第幾秒出事
const C=[{n:'全部順利',g:8,at:8,o:[4],p:['每一步都照計畫，撈回火箭，飛行和酬載的資料都完整。'],k:'全部正常'}];
ST.forEach((s,i)=>s[2]&&s[2].forEach(a=>{const at=a[2]??i;if(a[1]===4||a[1]===null)return;
  C.push({n:a[0],g:i,at,o:[a[1]],p:[DESC[a[0]]||a[3]],...at<4?{}:at===4?(a[1]===1?{k:'上升時解體',t:7}:{k:'高度不到',t:26}):at===5?{k:'艙體沒打開',t:28}:{k:/^落水太快/.test(a[0])?'熔斷器兩套都壞':'全部正常'}})}));
PRE.slice(1).forEach(([n,bad])=>{const{s,o}=sim(new Set(bad)),f=bad[0][0]==='f';C.push({n,g:5,at:5,o,p:story(s,o),x:NOTE(s),k:!s.m&&s.b?'主飛控斷電':CASE(s),t:!s.m?20:f?T300:28})});
let W,H,now=0,p=1,auto=true,t0=0,raf=0;const still=matchMedia('(prefers-reduced-motion:reduce)').matches;
const small=()=>W<700,G=i=>W*((small()?.06:.045)+i*(small()?.083:.07)),X0=()=>G(3),XT=()=>W*(small()?.47:.46),XE=()=>W*(small()?.77:.82);
const X=t=>t<28?X0()+t/28*(XT()-X0()):XT()+(t-28)/(TEND-28)*(XE()-XT()),B=()=>H-(small()?46:58),Y=a=>B()-Math.max(0,a)/3400*(B()-(small()?78:96));
const SEA=i=>W*(i===7?(small()?.81:.885):(small()?.955:.96)),alt=(c,t)=>{const a=c.alt,i=Math.min(a.length-1,Math.floor(t)),j=Math.min(a.length-1,i+1);return a[i]+(a[j]-a[i])*(t-i)};
const line=(c,a,b)=>{let d='';for(let t=a;t<b;t++)d+=`${d?'L':'M'}${X(t).toFixed(1)} ${Y(alt(c,t)).toFixed(1)}`;return d+`${d?'L':'M'}${X(b).toFixed(1)} ${Y(alt(c,b)).toFixed(1)}`};
const last=c=>c.alt.length-1;
// 出事的位置
function hit(q){if(q.o[0]===4&&q.at===8)return null;if(q.at<4)return[G(q.at),B()];const c=GOT[q.k];if(q.at===6)return[X(last(c)),B()];if(q.at>6)return[SEA(q.at),B()];return[X(q.t),Y(alt(c,q.t))]}
// 火箭走到哪裡為止：只在地面、飛到某一秒、或落海後再到撈回、讀資料
function plan(q){if(q.at<4)return[];const c=GOT[q.k],L=last(c),s=[[0,Math.min(28,L),1700]];if(L>28)s.push([28,L,1900]);const go=q.at>6?q.at:q.o[0]>=3?8:0;if(go)s.push(['sea',go,900]);return s}
const span=q=>plan(q).reduce((a,s)=>a+s[2],0)||1;
// 畫第 q 種狀況、進度 u（0 到 1）的樣子
function draw(q=C[now],u=p){const c=q.k&&GOT[q.k],S=[],col=`--c:var(${OUT[q.o[0]][2]})`,done=u>=1,h=hit(q);let left=u*span(q),t=0,sea=0;
  for(const[a,b,d]of plan(q)){const r=Math.min(1,left/d);if(left<=0)break;if(a==='sea')sea=r;else t=a+(b-a)*r;left-=d}
  S.push(`<path d="M0 ${B()}H${W}"/><rect x="${XT()}" y="${B()}" width="${W}" height="${H}" fill="#0e3350"/><rect x="0" y="${B()}" width="${XT()}" height="${H}" fill="#172531"/>`);
  S.push(`<line x1="${X0()}" x2="${XE()}" y1="${Y(3000)}" y2="${Y(3000)}" stroke-dasharray="2 7"/><text x="${XE()}" y="${Y(3000)-7}" text-anchor="end">3,000 m</text>`);
  for(const k in GOT)S.push(`<path class="all" d="${line(GOT[k],0,last(GOT[k]))}"/>`);
  ['組裝','檢查','上架','發射'].forEach((n,i)=>S.push(`<circle class="dot" cx="${G(i)}" cy="${B()}" r="6"/><text x="${G(i)}" y="${B()+27}" text-anchor="middle">${n}</text>`));
  S.push(`<text x="${X(last(GOT['全部正常']))}" y="${B()+27}" text-anchor="middle">落海</text>`);[['撈回',7],['讀資料',8]].forEach(([n,i])=>S.push(`<circle class="dot" cx="${SEA(i)}" cy="${B()}" r="6"/><text x="${Math.min(SEA(i),W-25)}" y="${B()+27}" text-anchor="middle">${n}</text>`));
  OUT.forEach((o,j)=>{const on=done&&q.o.includes(j),x=(j+.5)/5*W,w=Math.min(132,W/5-6);S.push(`<g style="--c:var(${o[2]})"><rect class="box ${on?'on':''}" x="${x-w/2}" y="12" width="${w}" height="32" rx="9"/><text class="lab ${on?'on':''}" x="${x}" y="33">${o[0]}</text></g>`)});
  let x=G(q.at),y=B(),ang=90;
  if(c){const e=Math.min(c.end,t);S.push(`<path class="got" d="${line(c,0,e)}"/>`);if(t>c.end)S.push(`<path class="lost" d="${line(c,c.end,t)}"/>`);
    x=X(t);y=Y(alt(c,t));const k=Math.max(0,Math.min(last(c)-.5,t-.5)),dy=Y(alt(c,k+.5))-Y(alt(c,k)),dx=X(k+.5)-X(k);if(t>1.5)ang=Math.atan2(dy,dx)*180/Math.PI+180;
    if(sea){const lx=X(last(c));S.push(`<path class="sea" d="M${lx} ${B()}H${x=lx+(SEA(plan(q).at(-1)[1])-lx)*sea}"/>`);ang=0;y=B()-9+(q.n==='沉下去'?sea*sea*(small()?44:54):0)}
    else if(t>=last(c)&&t>28){ang=0;y=B()-9}}
  const end=[x,y];
  if(h&&q.g<q.at&&q.g<4)S.push(`<path class="jump" style="${col}" d="M${G(q.g)} ${B()-8}Q${(G(q.g)+h[0])/2} ${Math.min(h[1],B()-90)-40} ${h[0]} ${h[1]}"/>`);
  if(done)q.o.forEach(j=>{const ox=(j+.5)/5*W;S.push(`<path class="to" style="--c:var(${OUT[j][2]})" d="M${end[0]} ${end[1]}C${end[0]} ${end[1]-60} ${ox} 110 ${ox} 45"/>`)});
  // 傘
  const a=c?alt(c,t):0,fall=c&&t>28.5&&!sea&&t<last(c),main=fall&&q.k!=='艙體沒打開'&&q.k!=='兩台飛控都壞'&&(c.main?t>c.main:q.k!=='熔斷器兩套都壞'&&a<300),dr=fall&&!main&&!['艙體沒打開','兩台飛控都壞','阻力傘沒張好'].includes(q.k);
  const L=small()?52:84;if(main||dr){const r=main?(small()?16:24):(small()?8:12),top=y-L/2-r*1.3;ang=90;S.push(`<path class="rope" d="M${x-r} ${top}L${x} ${y-L/2}L${x+r} ${top}"/><path class="chute" d="M${x-r} ${top}A${r} ${r} 0 0 1 ${x+r} ${top}Z"/>`)}
  const broke=done&&q.k==='上升時解體',ly=q.at<4||(c&&t<1.5)?y-L/2:y;
  S.push(`<image href="${IMG}" x="${-L/2}" y="${-L*.067}" width="${L}" height="${L*.134}" transform="translate(${sea?Math.min(x,W-L/2-3):x} ${ly}) rotate(${ang})" opacity="${broke?.35:1}"/>`);
  if(h&&(done||(c&&q.at<6&&t>=q.t))){const r=h[0]>W*.72?-1:1,ty=q.at<4?h[1]-L-14:q.at>5?h[1]-(small()?34:44):h[1]+(q.t<30&&q.t>19?34:5),mid=q.at<4&&h[0]<80;
    S.push(`<g style="${col}"><circle class="hit" cx="${h[0]}" cy="${h[1]}" r="9"/><text class="big" x="${mid?10:h[0]+r*(q.at<4?-10:16)}" y="${ty}" text-anchor="${r>0?'start':'end'}">${q.n}</text></g>`)}
  const el=$('#sky');el.setAttribute('viewBox',`0 0 ${W} ${H}`);el.style.height=H+'px';el.innerHTML=S.join('')}
function say(){const q=C[now];$('#say').setAttribute('aria-live',auto?'off':'polite');$('#say').innerHTML=`<div><b>${q.n}</b><span style="--c:var(${OUT[q.o[0]][2]})">結局：${q.o.map(j=>OUT[j][0]).join('或')}</span></div><p>${q.g<q.at&&q.g===0?'組裝時沒發現。':''}${q.p.join('')}${GOT[q.k]&&GOT[q.k].end===20?'主飛控壞掉後，地面站就收不到資料。這裡假設在第 20 秒壞掉。':''}</p>${REL(q.n)}`;
  root.querySelectorAll('[data-c]').forEach(b=>b.setAttribute('aria-pressed',+b.dataset.c===now));$('#play').textContent=auto?'暫停':'自動播放'}
function show(i){now=i;say();cancelAnimationFrame(raf);if(still){p=1;draw();return}t0=performance.now();p=0;raf=requestAnimationFrame(tick)}
function tick(n){const q=C[now],d=Math.max(span(q),300);p=Math.min(1,Math.max(0,n-t0)/d);draw();if(p<1||auto&&n-t0<d+3200)raf=requestAnimationFrame(tick);else if(auto)show((now+1)%C.length)}
$('#pick').innerHTML=GROUP.map(([n,g])=>`<div><h2>${n}</h2>${C.map((q,i)=>i&&g.includes(q.g)?`<button data-c="${i}" style="--c:var(${OUT[q.o[0]][2]})">${q.n}</button>`:'').join('')}</div>`).join('');
root.addEventListener('click',e=>{const b=e.target.closest('button');if(!b)return;if(b.id==='play'){auto=!auto;if(auto)show(now);else say()}else{auto=false;show(+b.dataset.c);MARK(C[now].n);$('#sky').scrollIntoView({block:'nearest'})}});
function fit(){const w=$('#stage').clientWidth-(innerWidth<=860?28:0);if(w<50||w===W)return;W=w;H=W<700?270:Math.round(Math.min(372,Math.max(330,W*.3)));draw()}
addEventListener('resize',fit);if(still)auto=false;let on=false;
return{show(){fit();on?auto&&show(now):show(0);on=true},hide(){cancelAnimationFrame(raf);p=1;draw()},has:n=>C.some(q=>q.n===n),go(n){fit();on=true;auto=false;show(C.findIndex(q=>q.n===n));$('#sky').scrollIntoView({block:'nearest'})}}
})($('#t-fly'));
// ---- 整棵樹 ----
const Tree=(root=>{let only=null;
// 開傘那一步的狀況從 PRE 和 sim 來，跟開傘頁同一套判斷
const K=Object.fromEntries(PRE.map(([n,b])=>[n,sim(new Set(b)).o])),CH=[['飛控判斷','兩台各自判斷',['主飛控斷電','兩台飛控都壞']],['放 CO₂','兩組一起推開艙體',['CO₂ 第一組沒放氣','艙體沒打開']],['阻力傘','先減速',['阻力傘沒張好']],['主傘','兩套熔斷器，離地 300 m',['熔斷器壞一套','熔斷器兩套都壞']]];
const leaf=(n,o,word)=>{const go=Fly.has(n)||n==='全部順利',t=go?'button':'span',dim=only!==null&&!(o&&o.includes(only));return`<${t} ${go?`data-go="${n}"`:''} class="${dim?'dim':''}" style="--c:var(${o?OUT[o[0]][2]:'--muted'})">${n}<small>${o?o.map(j=>OUT[j][0]).join('或'):word||'還沒定怎麼處理'}</small></${t}>`};
function draw(){$('#legend').innerHTML=OUT.map((o,j)=>`<button data-o="${j}" aria-pressed="${only===j}" style="--c:var(${o[2]})">${o[0]}</button>`).join('');
  $('#whole').innerHTML=ST.map((s,i)=>{const F=i===5?CH.map(c=>[c[0],c[1],c[2].map(n=>[n,K[n]])]):FLOW[i].map(f=>[f[0],f[1],f[2].map(k=>s[2][k]).map(a=>[a[0],a[1]===null?null:[a[1]],a[4]||a[3]])]);
    return`<div class="row"><h3>${s[0]}</h3><div class="in">${F.map(f=>`<div class="sub2"><b>${f[0]}<small>${f[1]}</small></b><div class="leaf">${f[2].map(a=>leaf(...a)).join('')}</div></div>`).join('')}</div></div>`}).join('')}
root.addEventListener('click',e=>{const b=e.target.closest('button');if(!b)return;if(b.dataset.go){location.hash='tree/'+encodeURIComponent(b.dataset.go);return}const j=+b.dataset.o;only=only===j?null:j;draw();$(`#legend [data-o="${j}"]`).focus()});
return{show:draw,hide(){}}})($('#t-tree'));
// ---- 開傘 ----
function chart(c){const X=t=>10+t/Math.max(c.fin,c.end)*350,mx=Math.max(3000,...c.alt),Y=a=>128-a/mx*106,gap=new Set(c.gap);let a='',b='',pen=0;
  c.alt.forEach((h,i)=>{const q=`${X(i).toFixed(1)} ${Y(h).toFixed(1)}`;b+=(i?'L':'M')+q;if(i>c.end||gap.has(i)){pen=0;return}a+=(pen?'L':'M')+q;pen=1});
  return`<svg class="alt" viewBox="0 0 370 150" role="img" aria-label="模擬的高度變化"><path d="M10 128H360"/><path class="lost" d="${b}"/><path class="on" d="${a}"/><text x="10" y="145" fill="#94A7BA" font-size="12">點火</text><text x="360" y="145" fill="#94A7BA" font-size="12" text-anchor="end">${Math.round(Math.max(c.fin,c.end))} 秒</text></svg><p class="cap">模擬的高度。${c.end<c.fin?'虛線是地面站收不到的部分。':'中間的缺口是訊號漏收。'}</p>`}
const end=o=>`<p class="end" style="--c:var(${OUT[o[0]][2]})">結局：${o.map(j=>OUT[j][0]).join('或')}</p>`;
const Chute=(root=>{let bad=new Set(['m']);const one=()=>sim(bad);
function draw(){  const{s,o}=one(),X=c=>(c+.5)/8*1000,Y=r=>[48,118,188][r],g=Object.fromEntries(N.map(n=>[n[0],n])),key=[...bad].sort().join();
  $('#chute').innerHTML=`<h2>開傘的時候</h2><p class="hint">選一種狀況，或直接點下面的格子讓它壞掉，再點一次就修好。這裡照設計畫（兩台飛控各自放 CO₂），還沒有實測。</p>
  <div class="pick">${PRE.map((p,i)=>`<button data-p="${i}" aria-pressed="${[...p[1]].sort().join()===key}">${p[0]}</button>`).join('')}</div>
  <div class="scroll"><div class="sub"><svg viewBox="0 0 1000 236" preserveAspectRatio="none" aria-hidden="true">${E.map(([a,b])=>{const A=g[a],B=g[b];return`<path class="${s[a]&&s[b]?'on':''}" d="M${X(A[3])} ${Y(A[4])}C${X(A[3])+62} ${Y(A[4])} ${X(B[3])-62} ${Y(B[4])} ${X(B[3])} ${Y(B[4])}"/>`}).join('')}</svg>
  ${N.map(n=>{const b=bad.has(n[0]),c=b?'bad':s[n[0]]?'':'off',fix=n[0]==='top'||n[0]==='sea'||n[0]==='main';return`<button class="n ${c}" ${fix?'tabindex="-1" style="cursor:default;':'style="'}left:${X(n[3])/10}%;top:${Y(n[4])}px" ${fix?'':`data-n="${n[0]}" aria-pressed="${b}"`}>${n[1]}<small>${b?'壞了':c==='off'?'沒有動作':n[2]}</small></button>`}).join('')}</div></div>
  <div class="res two2"><div><h3>會發生什麼</h3><ol>${story(s,o).map(t=>`<li>${t}</li>`).join('')}</ol>${end(o)}${NOTE(s)}</div><div><h3>地面站會看到</h3>${chart(GOT[!s.m&&s.cab&&s.dr&&s.main?'主飛控斷電':CASE(s)])}${s.m?'':'<p class="cap">主飛控壞掉後就收不到了。這裡假設在第 20 秒壞掉。</p>'}</div></div>`}
root.addEventListener('click',e=>{const b=e.target.closest('button');if(!b)return;const d=b.dataset;if(d.p)bad=new Set(PRE[d.p][1]);else if(d.n)bad.has(d.n)?bad.delete(d.n):bad.add(d.n);else return;draw();const q=d.p?`[data-p="${d.p}"]`:`[data-n="${d.n}"]`;root.querySelector(q).focus({preventScroll:true})});
return{show:draw,hide(){}}})($('#t-chute'));
// ---- 地面站 ---- STA：每秒一筆，x 是收到「到最高點」和「落海」的秒數，h 高度 v 垂直速度 e 東 n 北 b 電量 s 狀態 k 累計收到幾筆；沒收到是 null
const Gcs=(root=>{const NAME=Object.keys(STA),SS={3:'待發射',4:'上升',5:'最高點',6:'下降',7:'落海'};let c=0,T=-10,raf=0,last=0,run=true;
const D=()=>STA[NAME[c]],endT=()=>Math.ceil(D().fin)+20;
function frame(){const d=D(),n=Math.min(d.h.length,Math.floor(T)+11),X=t=>52+(t+10)/(endT()+10)*636,Y=a=>290-Math.max(-20,a)/3500*262;let p='',pen=0,j=-1;
  for(let i=0;i<n;i++){if(d.h[i]===null){pen=0;continue}p+=`${pen?'L':'M'}${X(i-10).toFixed(1)} ${Y(d.h[i]).toFixed(1)}`;pen=1;j=i}
  const late=T-(j-10),dead=late>=3,at=Math.max(j,0),big=Math.max(1200,...Object.values(STA).flatMap(q=>[...q.e,...q.n].map(Math.abs))),U=v=>150+v/big*120,V=v=>150-v/big*120;let m='';
  for(let i=0;i<=at;i++)if(d.e[i]!==null)m+=`${m?'L':'M'}${U(d.e[i]).toFixed(1)} ${V(d.n[i]).toFixed(1)}`;
  const ev=[['點火',0],['到最高點',d.x[0]],['落海',d.x[1]]];
  $('#gline').innerHTML=`${[0,1000,2000,3000].map(a=>`<path class="g" d="M52 ${Y(a)}H688"/>${innerWidth<700?`<text x="${a?686:56}" y="${Y(a)-7}" text-anchor="${a?'end':'start'}">`:`<text x="46" y="${Y(a)+5}" text-anchor="end">`}${a.toLocaleString()}</text>`).join('')}<text x="${X(0)}" y="312" text-anchor="middle">點火</text><text x="688" y="312" text-anchor="end">${endT()} 秒</text><path class="l" d="${p}"/>${j<0?'':`<circle class="${dead?'r':''}" cx="${X(j-10)}" cy="${Y(d.h[j])}" r="6" fill="#fff"/>`}<text x="${innerWidth<700?52:60}" y="${innerWidth<700?30:24}">高度（公尺）</text>`;
  $('#gmap').innerHTML=`<path class="g" d="M150 20V280M20 150H280"/><text x="156" y="34">北</text><text x="264" y="144">東</text><path class="m" d="${m}"/><circle cx="150" cy="150" r="5" fill="#fff"/>${d.e[at]===null?'':`<circle class="r" cx="${U(d.e[at])}" cy="${V(d.n[at])}" r="6"/>`}<path class="l" d="M30 282h${500/big*120}"/><text x="${36+500/big*120}" y="287">500 公尺</text>`;
  const N=$('#gnum');N.className='num'+(dead?' dead':'');const box=(k,v,u='',w='')=>`<div class="${w}"><span>${k}</span><b>${v}<small>${u}</small></b></div>`;
  N.innerHTML=box('狀態',dead?`${Math.floor(late)} 秒沒收到訊號`:SS[d.s[at]],'','wide')+box('時間',`${T<0?'−':'+'}${Math.abs(Math.floor(T))}`,'秒')+box('高度',Math.round(d.h[at]).toLocaleString(),'m')+box('垂直速度',Math.round(d.v[at]),'m/s')+box('電池',d.b[at].toFixed(2),'V')+box('收到',d.k[at].toLocaleString(),'筆','wide');
  $('#ev').innerHTML=ev.map(([x,t])=>`<li class="${t===null||T<t?'no':''}"><span>${x}</span><span>${t===null?(dead||T>=endT()-1?'沒收到':'等待中'):T<t?'等待中':`${t} 秒`}</span></li>`).join('')+(dead&&T<=endT()?`<li class="bad"><span>訊號中斷</span><span>${j-10} 秒</span></li>`:'');
  $('#seek').value=T;$('#seek').setAttribute('aria-valuetext',`${Math.floor(T)} 秒`);$('#gplay').textContent=run&&T<endT()?'暫停':T>=endT()?'重播':'播放'}
function build(){$('#gpick').innerHTML=NAME.map((n,i)=>`<button data-g="${i}" aria-pressed="${i===c}">${n}</button>`).join('');
  $('#gcs').innerHTML=`<div><svg id="gline" viewBox="0 0 700 322" role="img" aria-label="收到的高度"></svg><div style="display:flex;gap:14px;align-items:center"><button class="go" id="gplay" style="margin:8px 0 0;min-width:96px"></button><input type="range" id="seek" aria-label="時間" min="-10" max="${endT()}" step="1"></div></div><div id="gnum" class="num"></div><div class="mapr"><svg id="gmap" viewBox="0 0 300 300" role="img" aria-label="從上面看的位置"></svg><div><h3>地面站收到的</h3><p class="what">高度、速度、位置和電量，每秒 5 筆。高度是用氣壓換算的，會跟真正的高度有些差距。線的缺口是漏收；主飛控壞掉後就收不到，備援飛控沒有無線電。</p></div></div><div><h3>事件</h3><ul id="ev"></ul></div>`;frame()}
function tick(n){if(!run)return;T=Math.min(endT(),T+Math.min(.1,(n-last)/1000)*10);last=n;frame();if(T<endT())raf=requestAnimationFrame(tick);else{run=false;frame()}}
const play=()=>{cancelAnimationFrame(raf);run=true;last=performance.now();raf=requestAnimationFrame(tick)};
root.addEventListener('click',e=>{const b=e.target.closest('button');if(!b)return;if(b.dataset.g){c=+b.dataset.g;T=-10;build();play();root.querySelector(`[data-g="${c}"]`).focus({preventScroll:true})}else if(b.id==='gplay'){if(run){run=false;frame()}else{if(T>=endT())T=-10;play()}}});
root.addEventListener('input',e=>{if(e.target.id!=='seek')return;run=false;T=+e.target.value;frame()});
return{show(){build();if(matchMedia('(prefers-reduced-motion:reduce)').matches){run=false;T=endT();frame()}else if(run)play()},hide(){cancelAnimationFrame(raf)}}})($('#t-gcs'));
const TAB={fly:Fly,all:Tree,chute:Chute,gcs:Gcs},PANE={all:'tree'};let tab=null;
return{hide(){if(tab)TAB[tab].hide();tab=null},open(id,go){if(tab&&tab!==id)TAB[tab].hide();tab=id;ROOT.querySelectorAll('.tab').forEach(x=>{x.hidden=x.id!=='t-'+(PANE[id]||id)});go?Fly.go(go):TAB[id].show(id)}};
