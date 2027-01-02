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
  document.addEventListener("click", (e) => { if (!header.contains(e.target)) setMenu(false); });
  document.addEventListener("keydown", (e) => {
    if (e.key === "Escape" && nav.classList.contains("is-open")) { setMenu(false); menu.focus(); }
  });

  const reduced = matchMedia("(prefers-reduced-motion: reduce)");
  const film = $(".film");
  if (film) {          // 首頁開場：字隨捲動淡出；頁首跟著影片換深淺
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
      over();
    });
    let waiting = false;
    const over = () => {
      if (waiting) return;
      waiting = true;
      requestAnimationFrame(() => {
        waiting = false;
        header.classList.toggle("is-over", root.classList.contains("film-live") && film.getBoundingClientRect().bottom > header.offsetHeight);
      });
    };
    over();
    addEventListener("scroll", over, { passive: true });
    addEventListener("resize", over);
    // 帶著段落的網址：影片的長度要等程式量完才對，量完再捲一次
    if (location.hash.length > 1) {
      const spot = document.getElementById(location.hash.slice(1));
      const land = () => spot && spot.scrollIntoView({ behavior: "instant" });
      addEventListener("load", () => { land(); requestAnimationFrame(land); });
    }
  }

  // 時程和審查兩段都是滿版，滾一下就換到下一段並停住
  const pages = $$(".schedule, .gates");
  const MOVE = 620;          // 換頁動畫（毫秒）
  const QUIET = 140;         // 觸控板的慣性停多久才算下一次
  let moving = false;
  let lastWheel = 0;
  let locked = false;
    const box = $(".mail");
  const fits = () => pages.length > 1 && !reduced.matches && matchMedia("(min-width: 60.01rem)").matches &&
    pages.every((p) => p.offsetHeight <= innerHeight + 2);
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
    if (box && box.open) { e.preventDefault(); return; }
    const quiet = e.timeStamp - lastWheel > QUIET;
    lastWheel = e.timeStamp;
    if (moving) { e.preventDefault(); locked = true; return; }
    if (!fits()) return;
    const top = (p) => Math.floor(p.getBoundingClientRect().top + scrollY + 0.01);
    const stops = pages.map(top);
    const y = scrollY, first = stops[0], end = stops[stops.length - 1];
    const down = e.deltaY > 0;
    if (down ? y < first - 2 || y >= end - 2 : y <= first + 2 || y > end + 2) { locked = false; return; }
    e.preventDefault();
    if (locked && !quiet) return;          // 同一次滑動的慣性，不要連跳兩頁
    locked = true;
    const to = down ? stops.find((s) => s > y + 2) : stops.findLast((s) => s < y - 2);
    if (to !== undefined) glide(to);
  }, { passive: false });

  // 飛行模擬：高度和速度是 OpenRocket 算的，這裡只負責照時間畫出來
  const sim = $(".sim");
  if (sim) {
    const stage = $(".sim-stage", sim), range = $(".sim-range", sim), play = $(".sim-play", sim);
    const end = +stage.dataset.end, peak = +stage.dataset.top;
    const track = stage.dataset.track.split(";").map((r) => r.split(",").map(Number));
    const from = (els) => els.map((el) => [+(el.dataset.from ?? el.dataset.go), el]);
    const craft = from($$(".craft", sim)), says = from($$(".sim-say li", sim)), legs = from($$(".sim-legs button", sim));
    const read = (n) => $(`[data-read="${n}"]`, sim);
    const out = { time: read("time"), height: read("height"), speed: read("speed") };
    const at = (t) => {
      let i = track.findIndex((r) => r[0] >= t);
      i = i < 0 ? track.length - 1 : Math.max(i, 1);
      const a = track[i - 1], b = track[i], k = Math.min(Math.max((t - a[0]) / (b[0] - a[0]), 0), 1);
      return a.map((v, n) => v + (b[n] - v) * k);
    };
    // 整趟用同一個倍速，時間比例才是真的。1 倍就是真實時間
    const speeds = $$("[data-speed]", sim);
    let rate = +speeds.find((b) => b.getAttribute("aria-pressed") === "true").dataset.speed;
    const pick = (list, t, cls) => {
      const now = list.findLast(([s]) => s <= t + 0.005) || list[0];
      list.forEach((x) => x[1].classList.toggle(cls, x === now));
      return now[1];
    };
    const LEAN = { "craft-burn": 4.83, "craft-coast": 12.16 };      // 算圖時箭身就斜了幾度
    let t = 0, raf = 0, last = 0, started = false;
    const comma = (n) => Math.round(n).toLocaleString("en-US");
    const draw = () => {
      const [, height, speed, tilt] = at(t);
      stage.style.setProperty("--x", `${(t / end * 100).toFixed(3)}%`);
      stage.style.setProperty("--y", `${(100 - height / peak * 100).toFixed(3)}%`);
      stage.classList.toggle("is-past", t >= legs[1][0]);
      const s = Math.round(t);
      out.time.textContent = `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
      out.height.textContent = comma(height);
      out.speed.textContent = comma(speed);
      const on = pick(craft, t, "is-on"), lean = LEAN[on.classList[1]];
      if (lean) on.style.rotate = `${(tilt - lean).toFixed(1)}deg`;
      pick(says, t, "is-on");
      pick(legs, t, "is-on");
      range.value = t;
      range.style.setProperty("--x", `${t / end * 100}%`);
      range.setAttribute("aria-valuetext", `升空後 ${s >= 60 ? `${Math.floor(s / 60)} 分 ` : ""}${s % 60} 秒，高度 ${comma(height)} 公尺`);
      play.textContent = raf ? "暫停" : t >= end ? "重播" : "播放";
    };
    const go = (to) => { t = Math.min(Math.max(to, 0), end); draw(); };
    const stop = () => { cancelAnimationFrame(raf); raf = 0; draw(); };
    const step = (now) => {
      t = Math.min(t + Math.min(now - last, 250) / 1000 * rate, end);
      last = now;
      raf = t < end ? requestAnimationFrame(step) : 0;
      draw();
    };
    const start = () => {
      started = true;
      if (raf) return;
      if (t >= end) go(0);
      last = performance.now();
      raf = requestAnimationFrame(step);
      draw();
    };
    play.addEventListener("click", () => raf ? stop() : start());
    speeds.forEach((b) => b.addEventListener("click", () => {      // 換倍速從現在的位置繼續播
      rate = +b.dataset.speed;
      speeds.forEach((x) => x.setAttribute("aria-pressed", String(x === b)));
      start();
    }));
    range.addEventListener("input", () => { started = true; const to = +range.value; stop(); go(to); });
    range.addEventListener("keydown", (e) => {       // 鍵盤一次走 2 秒，翻頁鍵走 10 秒
      const d = { ArrowRight: 2, ArrowUp: 2, ArrowLeft: -2, ArrowDown: -2, PageUp: 10, PageDown: -10 }[e.key];
      if (!d) return;
      e.preventDefault();
      started = true;
      const to = t + d;
      stop();
      go(to);
    });
    legs.forEach(([s, el]) => el.addEventListener("click", () => { started = true; stop(); go(s); if (!reduced.matches) start(); }));
    go(reduced.matches ? end : 0);
    let paused = false;
    new IntersectionObserver(([en]) => {
      if (en.intersectionRatio < 0.3) { if (raf) { stop(); paused = true; } return; }
      if (en.intersectionRatio >= 0.6 && !reduced.matches && (!started || paused)) { paused = false; start(); }
    }, { threshold: [0, 0.3, 0.6] }).observe(stage);
  }

  // 問答：電腦版固定開著一題，右邊才不會空掉
  const wide = matchMedia("(min-width: 60.01rem)");
  $$(".faq summary").forEach((s) => s.addEventListener("click", (e) => {
    if (wide.matches && s.parentElement.open) e.preventDefault();
  }));
  const openOne = () => { if (wide.matches && $(".faq") && !$(".faq details[open]")) $(".faq details").open = true; };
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

  if (box) {
    // 公司名稱試印：小圖和實際大小的箭身一起換
    const input = $("#company");
    const names = $$(".try-name");
    const mail = $("#partner-mail");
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
      names.forEach((n) => n.style.setProperty("--chars", Math.max(chars, 1).toFixed(1)));
      letter(v);
    });
    $(".try-form").addEventListener("submit", (e) => { e.preventDefault(); mail.click(); });
  }
})();
