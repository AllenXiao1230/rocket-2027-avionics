// 首頁和分頁的互動：點火箭拉開內容、飛行電腦故障、尾翼振動、版本切換、前後對照、更新紀錄篩選。撰寫：◆CC（鄭子傑）2027-01-02
(() => {
  const $ = (s, el = document) => el.querySelector(s);
  const $$ = (s, el = document) => [...el.querySelectorAll(s)];
  const still = matchMedia("(prefers-reduced-motion: reduce)");

  // 首頁的火箭：點哪一段，下面就拉開哪一段。再點一次或按「收起」就收回去
  const rk = $(".h-rocket .rk"), drawer = $(".drawer"), segs = $$(".seg");
  if (rk && drawer) {
    const keys = segs.map((s) => s.id), narrow = matchMedia("(max-width: 45rem)"), home = $(".h-rocket");
    const how = () => still.matches ? "instant" : "smooth";
    let now = -1;
    const show = (key) => {
      now = keys.indexOf(key);
      const open = now >= 0;
      drawer.classList.toggle("is-open", open);
      home.classList.toggle("is-open", open);
      rk.classList.toggle("is-picked", open);
      if (open) segs.forEach((s, i) => s.classList.toggle("is-on", i === now));      // 收起時內容先留著，等拉上了才藏
      [$$(".rk-seg", rk), $$(".rk-names li", rk)].forEach((row) => row.forEach((el, i) => {
        el.classList.toggle("is-on", i === now);
        el.classList.toggle("is-before", open && i < now);
        el.classList.toggle("is-after", open && i > now);
      }));
      $$(".rk-names a", rk).forEach((a, i) => a.setAttribute("aria-expanded", String(i === now)));
    };
    drawer.addEventListener("transitionend", (e) => { if (e.target === drawer && now < 0) segs.forEach((s) => s.classList.remove("is-on")); });
    // 電腦：火箭留在畫面上，只捲到標題露出來。手機的火箭佔滿一個畫面，直接捲到內容
    const look = (behavior) => {
      const seg = segs[now];
      if (narrow.matches) { seg.scrollIntoView({ behavior }); return; }
      const r = rk.getBoundingClientRect(), b = $(".rk-body", rk).getBoundingClientRect(), t = $("h2", seg).getBoundingClientRect();
      const over = t.bottom + 24 - innerHeight;
      const by = b.top < 84 ? r.top - 84 : over > 0 ? Math.min(over, b.top - 84) : 0;
      if (by) scrollBy({ top: by, behavior });
    };
    const back = () => { const y = (narrow.matches ? home : rk).getBoundingClientRect().top; if (y < 0) scrollBy({ top: y - 84, behavior: how() }); };
    const go = (key) => { history.pushState(null, "", key ? `#${key}` : "#rocket"); show(key); };
    document.addEventListener("click", (e) => {
      const a = e.target.closest("[data-seg], [data-seg-go], [data-seg-close]");
      if (!a || e.ctrlKey || e.metaKey || e.shiftKey) return;
      e.preventDefault();
      const key = a.hash ? a.hash.slice(1) : "";
      if (!key || (a.dataset.seg && key === keys[now])) {
        const was = $(`.rk-names [data-seg="${keys[now]}"]`, rk);
        go(""); back(); if (was && !a.dataset.seg) was.focus({ preventScroll: true });
        return;
      }
      go(key);
      look(a.dataset.seg ? how() : "instant");
    });
    addEventListener("popstate", () => {       // 跳到頁內別的地方時不要收起來，不然捲到一半版面會縮短
      const key = location.hash.slice(1);
      if (!key || key === "rocket" || keys.includes(key)) show(key);
    });
    if (keys.includes(location.hash.slice(1))) {
      show(location.hash.slice(1));
      const land = () => { scrollBy({ top: rk.getBoundingClientRect().top - 84, behavior: "instant" }); look("instant"); };
      addEventListener("load", () => { land(); requestAnimationFrame(() => requestAnimationFrame(land)); setTimeout(land, 120); });
    }
  }

  // 航電：關掉一台，看另一台怎麼接手
  const breaks = $$("[data-break]");
  if (breaks.length) {
    const title = $(".twin-out b"), text = $(".twin-out span");
    let dead = "";
    breaks.forEach((b) => b.addEventListener("click", () => {
      dead = dead === b.dataset.break ? "" : b.dataset.break;
      breaks.forEach((x) => {
        const off = x.dataset.break === dead;
        x.setAttribute("aria-pressed", String(off));
        x.textContent = off ? `修好 ${x.dataset.break}` : `讓 ${x.dataset.break} 故障`;
      });
      $$(".chain").forEach((c) => c.classList.toggle("is-dead", c.dataset.chain === dead));
      const other = dead === "A" ? "B" : "A";
      title.textContent = dead ? "小傘照樣放出" : "小傘放出";
      text.textContent = dead ? `${other} 自己判斷，用自己的氣瓶推開箭身` : "兩組氣瓶一起推開箭身";
    }));
  }

  // 酬載：敲一下，尾翼來回擺，光的強弱跟著變，慢慢停下來
  const tap = $("#tap");
  if (tap) {
    const fin = $(".f-fin"), fibre = $(".f-fibre"), glow = $(".f-glow"), lamp = $(".f-lamp"), trace = $(".f-trace");
    const full = trace.getAttribute("d");
    const LAST = 4200;
    let raf = 0;
    const swing = (k) => Math.exp(-k * 2.38) * Math.sin(k * 23.8);      // k 從 0 到 1，跟靜態圖同一條曲線
    const pose = (k) => {
      const s = k < 1 ? swing(k) : 0, dx = s * 62;
      fin.setAttribute("d", `M160 384Q160 220 ${160 + dx} 60`);
      fibre.setAttribute("d", `M171 384Q171 220 ${171 + dx} 66`);
      [glow, lamp].forEach((c) => c.setAttribute("cx", 171 + dx));
      glow.setAttribute("r", 26 + s * 20);
      glow.style.opacity = 0.35 + s * 0.3;
      let d = "M360 222";
      for (let i = 1; i <= Math.min(k, 1) * 100; i++) d += `L${360 + i * 5} ${(222 - 130 * swing(i / 100)).toFixed(1)}`;
      trace.setAttribute("d", d);
    };
    const run = () => {
      cancelAnimationFrame(raf);
      if (still.matches) { trace.setAttribute("d", full); return; }
      const t0 = performance.now();
      const step = (now) => {
        const k = Math.max(0, now - t0) / LAST;
        pose(k);
        if (k < 1) raf = requestAnimationFrame(step);
      };
      raf = requestAnimationFrame(step);
    };
    tap.addEventListener("click", run);
    const seen = new IntersectionObserver(([en]) => { if (en.isIntersecting) { seen.disconnect(); run(); } }, { threshold: 0.6 });
    seen.observe($(".flutter-art"));
  }

  // 進度：切換版本。點大版會展開底下的小版，再點一次收起；左右方向鍵也可以
  const tabs = $$(".v-tabs button"), versions = $$(".version");
  if (tabs.length) {
    const big = (i) => tabs[i].parentElement.dataset.m;
    const fold = (m) => tabs.forEach((b) => {            // 一次只展開一個大版，m 給空字串就全部收起
      b.parentElement.classList.toggle("is-open", b.parentElement.dataset.m === m);
      if (b.hasAttribute("aria-expanded")) b.setAttribute("aria-expanded", String(b.parentElement.dataset.m === m));
    });
    const show = (i, scroll) => {
      if (tabs[i].parentElement.classList.contains("v-minor") || tabs[i].hasAttribute("aria-expanded")) fold(big(i)); else fold("");
      tabs.forEach((b, n) => b.setAttribute("aria-pressed", String(n === i)));
      versions.forEach((v, n) => v.classList.toggle("is-on", n === i));
      $$("[data-step]").forEach((b) => { b.disabled = !tabs[i + Number(b.dataset.step)]; });
      const row = $(".v-tabs"), li = tabs[i].parentElement;
      const center = () => { if (row.scrollWidth > row.clientWidth) row.scrollTo({ left: li.offsetLeft - (row.clientWidth - li.offsetWidth) / 2, behavior: scroll && !still.matches ? "smooth" : "instant" }); };
      center();
      setTimeout(center, 360);                     // 展開的動畫跑完，寬度才定下來
    };
    tabs.forEach((b, i) => {
      b.addEventListener("click", () => {
        if (b.getAttribute("aria-expanded") === "true") {          // 已經展開：第一次點回大版本身，再點就收起
          if (b.getAttribute("aria-pressed") === "true") { fold(""); return; }
        }
        show(i, true);
      });
      b.addEventListener("keydown", (e) => {
        const to = i + ({ ArrowRight: 1, ArrowLeft: -1 }[e.key] || 0);
        if (to === i || !tabs[to]) return;
        e.preventDefault();
        show(to, true);
        const go = (n) => { tabs[to].focus({ preventScroll: true }); if (document.activeElement !== tabs[to] && n) requestAnimationFrame(() => go(n - 1)); };
        go(30);                                    // 小版剛展開時還看不到，要等它出現才能移焦點
      });
    });
    const steps = $$("[data-step]"), now = () => tabs.findIndex((b) => b.getAttribute("aria-pressed") === "true");
    steps.forEach((b) => b.addEventListener("click", () => { const to = now() + Number(b.dataset.step); if (tabs[to]) show(to, true); }));
    show(tabs.length - 1);                       // 一打開先看現在的版本
    $$("img", $(".v-list")).forEach((img) => { img.loading = "eager"; });      // 切換時不要等圖
  }

  // 每個部分怎麼改：一次看一個
  const parts = $$(".sys-tabs button"), systems = $$(".system");
  const part = (i) => {
    parts.forEach((b, n) => b.setAttribute("aria-pressed", String(n === i)));
    systems.forEach((s, n) => s.classList.toggle("is-on", n === i));
  };
  parts.forEach((b, i) => b.addEventListener("click", () => part(i)));
  if (parts.length) part(0);

  // 前後對照：拖曳分隔線
  $$(".compare-pic").forEach((box) => {
    const input = $("input", box);
    const cut = () => {
      box.style.setProperty("--cut", `${input.value}%`);
      input.setAttribute("aria-valuetext", `左邊 ${Math.round(input.value)}% 是改版前`);
    };
    // 整張圖都能拖，不用剛好抓到中間那條線
    const at = (e) => { const r = box.getBoundingClientRect(); input.value = ((e.clientX - r.left) / r.width) * 100; cut(); };
    input.addEventListener("pointerdown", (e) => { if (e.pointerType === "mouse" && e.button === 0) { e.preventDefault(); input.focus({ focusVisible: false }); } input.setPointerCapture(e.pointerId); at(e); });
    input.addEventListener("pointermove", (e) => { if (input.hasPointerCapture(e.pointerId)) at(e); });
    input.addEventListener("input", cut);
    cut();
  });

  // 更新紀錄：只看某一組，整個月都沒有就收起來
  const filters = $$(".log-filter button");
  filters.forEach((b) => b.addEventListener("click", () => {
    filters.forEach((x) => x.setAttribute("aria-pressed", String(x === b)));
    $(".log").classList.add("is-all");
    $$(".month").forEach((m) => {
      const rows = $$("li", m);
      rows.forEach((li) => { li.hidden = Boolean(b.dataset.f) && li.dataset.group !== b.dataset.f; });
      m.hidden = rows.every((li) => li.hidden);
    });
  }));

  const more = $(".log-more button");
  if (more) more.addEventListener("click", () => $(".log").classList.add("is-all"));

  // 企劃書最後的寫信按鈕，跟上面同一個選擇視窗
  const box = $(".mail");
  $$("[data-mail]").forEach((a) => a.addEventListener("click", (e) => { if (box) { e.preventDefault(); box.showModal(); } }));
})();
