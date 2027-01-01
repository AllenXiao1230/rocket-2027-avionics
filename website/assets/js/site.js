(() => {
  const $ = (s, el = document) => el.querySelector(s);
  const $$ = (s, el = document) => [...el.querySelectorAll(s)];
  const root = document.documentElement;
  root.classList.add("js");

  // 手機選單
  const header = $(".site-header");
  const menu = $(".menu-button");
  const nav = $("#site-nav");
  const setMenu = (open) => {
    menu.setAttribute("aria-expanded", String(open));
    nav.classList.toggle("is-open", open);
  };
  menu.addEventListener("click", () => setMenu(menu.getAttribute("aria-expanded") !== "true"));
  nav.addEventListener("click", (e) => e.target.closest("a") && setMenu(false));
  header.addEventListener("focusout", (e) => {
    if (e.relatedTarget && !header.contains(e.relatedTarget)) setMenu(false);
  });
  document.addEventListener("keydown", (e) => {
    if (e.key === "Escape" && nav.classList.contains("is-open")) {
      setMenu(false);
      menu.focus();
    }
  });

  // 開場：字隨捲動淡出；頁首跟著影片換深淺
  const film = $(".film");
  const intro = $(".film-intro");
  const introEnd = Number(film.dataset.intro) || 1;
  const headNavy = Number(film.dataset.headNavy) || Infinity;
  film.addEventListener("film:frame", ({ detail }) => {
    const live = root.classList.contains("film-live");
    const left = live ? Math.max(0, 1 - detail.time / introEnd) : 1;
    intro.style.opacity = left.toFixed(3);
    intro.classList.toggle("is-gone", left < 0.2);
    // 落海鏡頭上半是亮橘色天空，字幕用白字，頁首要用深藍才看得清
    header.dataset.ink = detail.time >= headNavy ? "navy" : detail.ink;
    queue();
  });

  // 沿著箭身走：直向捲動換成橫向移動
  const walk = $(".walk");
  const stage = $(".walk-stage");
  const track = $(".walk-track");
  const rocket = $(".walk-rocket");
  const bar = $(".walk-bar i");
  const mm = $(".walk-mm");
  const LENGTH = 2872;
  const PACE = 2.3;   // 往下捲 1 px，箭身走 2.3 px，才不用捲太久
  const reduced = matchMedia("(prefers-reduced-motion: reduce)");
  let distance = 0;
  let queued = false;

  const update = () => {
    queued = false;
    header.classList.toggle("is-over", root.classList.contains("film-live") && film.getBoundingClientRect().bottom > header.offsetHeight);
    if (!distance) return;
    const x = Math.min(distance, Math.max(0, -walk.getBoundingClientRect().top)) * PACE;
    track.style.transform = `translate3d(${-x}px,0,0)`;
    const start = rocket.parentElement.offsetLeft;
    const at = Math.min(1, Math.max(0, (x + innerWidth / 2 - start) / rocket.offsetWidth));
    bar.style.transform = `scaleX(${at})`;
    mm.textContent = `離鼻尖 ${Math.round(at * LENGTH).toLocaleString("en-US")} 公釐`;
  };
  const queue = () => {
    if (!queued) { queued = true; requestAnimationFrame(update); }
  };
  const stops = $$(".stop");
  const measure = () => {
    // 讀到一半改變視窗大小：記下進度，重算後回到同一個位置
    const top = -walk.getBoundingClientRect().top;
    const ratio = distance && top > 0 && top < distance ? top / distance : null;
    walk.classList.toggle("is-live", !reduced.matches);
    // 畫面太矮或字放太大，說明放不進一個畫面，就改成左右捲
    const live = !reduced.matches && stops.every((s) => s.offsetTop + s.offsetHeight < stage.clientHeight - header.offsetHeight - 44);
    walk.classList.toggle("is-live", live);
    distance = live ? Math.max(0, track.offsetWidth - root.clientWidth) / PACE : 0;
    walk.style.height = live ? `${distance + stage.offsetHeight}px` : "";
    if (!live) track.style.transform = "";
    if (live) stage.scrollLeft = 0;
    ["tabindex", "role", "aria-label"].forEach((name, i) => {
      if (live) stage.removeAttribute(name);
      else stage.setAttribute(name, ["0", "region", "沿著箭身走一趟，可以左右捲動"][i]);
    });
    if (live && ratio !== null) scrollTo({ top: walk.getBoundingClientRect().top + scrollY + ratio * distance, behavior: "instant" });
    queue();
  };
  measure();
  addEventListener("resize", measure);
  addEventListener("scroll", queue, { passive: true });
  reduced.addEventListener("change", measure);
  if (document.fonts) document.fonts.ready.then(measure);

  // 箭身很長，快到這一段時五張圖一起載，不然跳著捲會先看到空白
  if ("IntersectionObserver" in window) {
    const near = new IntersectionObserver((entries) => {
      if (!entries.some((en) => en.isIntersecting)) return;
      near.disconnect();
      $$("img", rocket).forEach((img) => { img.loading = "eager"; });
    }, { rootMargin: "250% 0px" });
    near.observe(walk);
  }

  // 滿版的幾段一次滑一頁：滾一下就換到下一頁並停住
  const pages = $$(".gates, .team, .tests, .faq, .schedule, .partner");
  const MOVE = 620;          // 換頁動畫（毫秒）
  const QUIET = 140;         // 觸控板的慣性停多久才算下一次
  let moving = false;
  let lastWheel = 0;
  let locked = false;
  const fits = () => !reduced.matches && matchMedia("(min-width: 60.01rem)").matches &&
    pages.slice(0, -1).every((p) => p.offsetHeight <= innerHeight + 2);
  const glide = (to) => {
    const from = scrollY, t0 = performance.now();
    moving = true;
    const step = (now) => {
      const k = Math.min((now - t0) / MOVE, 1);
      const e = k < 0.5 ? 4 * k ** 3 : 1 - (-2 * k + 2) ** 3 / 2;
      scrollTo({ top: from + (to - from) * e, behavior: "instant" });
      if (k < 1) requestAnimationFrame(step);
      else moving = false;
    };
    requestAnimationFrame(step);
  };
  addEventListener("wheel", (e) => {
    if (e.ctrlKey || !e.deltaY || Math.abs(e.deltaX) > Math.abs(e.deltaY)) return;
    if ($(".mail").open) { e.preventDefault(); return; }
    const quiet = e.timeStamp - lastWheel > QUIET;
    lastWheel = e.timeStamp;
    if (moving) { e.preventDefault(); locked = true; return; }
    if (!fits()) return;
    const top = (p) => Math.floor(p.getBoundingClientRect().top + scrollY + 0.01);
    const stops = [top(walk) + walk.offsetHeight - innerHeight, ...pages.map(top)];
    // 最後一站連頁尾一起看；只差一點點就直接停在最底
    const last = stops.pop() - header.offsetHeight, bottom = root.scrollHeight - innerHeight;
    stops.push(bottom - last < 40 ? bottom : last);
    const y = scrollY, first = stops[0], end = stops[stops.length - 1];
    const down = e.deltaY > 0;
    if (down ? y < first - 2 || y >= end - 2 : y <= first + 2 || y > end + 2) { locked = false; return; }
    e.preventDefault();
    if (locked && !quiet) return;          // 同一次滑動的慣性，不要連跳兩頁
    locked = true;
    const to = down ? stops.find((s) => s > y + 2) : stops.findLast((s) => s < y - 2);
    if (to !== undefined) glide(to);
  }, { passive: false });

  // 問答：電腦版固定開著一題，右邊才不會空掉
  const wide = matchMedia("(min-width: 60.01rem)");
  $$(".faq summary").forEach((s) => s.addEventListener("click", (e) => {
    if (wide.matches && s.parentElement.open) e.preventDefault();
  }));
  const openOne = () => { if (wide.matches && !$(".faq details[open]")) $(".faq details").open = true; };
  wide.addEventListener("change", openOne);
  openOne();                                      // 手機版一開始全部收起

  // 賽程：過了截止日標成完成
  const today = new Date();
  const items = $$(".dates li");
  items.forEach((li) => {
    if (today > new Date(`${li.dataset.end}T23:59:59+08:00`)) li.classList.add("is-done");
  });
  const next = items.find((li) => !li.classList.contains("is-done"));
  if (next) next.classList.add("is-next");
  items.forEach((li) => {
    const label = li.classList.contains("is-done") ? "已完成" : li === next ? "下一步" : "";
    if (!label) return;
    const el = document.createElement("span");
    el.className = "state";
    el.textContent = label;
    $("time", li).append(el);
  });

  // 公司名稱試印：小圖和實際大小的箭身一起換
  const input = $("#company");
  const names = [$(".try-name"), $(".walk-name")];
  const mail = $("#partner-mail");
  const box = $(".mail");
  // 不是每台電腦都設好寄信程式，所以讓人選 Gmail、Outlook 或寄信程式
  const WAYS = {
    gmail: (s, b) => `https://mail.google.com/mail/?view=cm&fs=1&to=rocafarocket@gmail.com&su=${s}&body=${b}`,
    outlook: (s, b) => `https://outlook.live.com/mail/0/deeplink/compose?to=rocafarocket@gmail.com&subject=${s}&body=${b}`,
    app: (s, b) => `mailto:rocafarocket@gmail.com?subject=${s}&body=${b}`,
  };
  const letter = (v) => {
    const s = encodeURIComponent(v ? `RAPTOR 合作洽詢：${v}` : "RAPTOR 合作洽詢");
    const b = encodeURIComponent(`RAPTOR 團隊你好：\r\n\r\n我們是${v || "（公司名稱）"}，想了解合作的方式。\r\n想支持的項目：\r\n聯絡人與電話：\r\n`);
    $$("[data-way]", box).forEach((a) => { a.href = WAYS[a.dataset.way](s, b); });
  };
  letter("");
  mail.addEventListener("click", (e) => { e.preventDefault(); box.showModal(); });
  box.addEventListener("click", (e) => { if (e.target === box || e.target.closest("a, button")) box.close(); });
  const copy = $("#copy-mail");
  copy.addEventListener("click", async () => {
    try {
      await navigator.clipboard.writeText("rocafarocket@gmail.com");
      copy.textContent = "已複製";
    } catch {
      copy.textContent = "rocafarocket@gmail.com";
    }
    setTimeout(() => { copy.textContent = "複製信箱"; }, 2500);
  });
  input.addEventListener("input", () => {
    const v = input.value.trim();
    names.forEach((n) => { n.textContent = v || "你的公司"; });
    // 中文算一個字寬，英數算半個多一點
    const chars = [...(v || "你的公司")].reduce((s, c) => s + (c.charCodeAt(0) < 256 ? 0.62 : 1), 0);
    names[1].style.setProperty("--chars", Math.max(chars, 1).toFixed(1));
    letter(v);
  });
  $(".try-form").addEventListener("submit", (e) => { e.preventDefault(); mail.click(); });
})();
