/* 開場影片：往下捲一下或按「看它怎麼飛」就開始播，播完才進下一段。
   放在 <head>，不要加 defer：畫出第一眼之前就要決定用影片版或靜態版，版面才不會跳。
   減少動態、省流量、沒有 JS、影片載不到時，停在 film.css 的靜態版（一張圖配一段字）。
   HTML 裡的時間（字幕、高度、白霧）單位都是秒。 */
(() => {
  "use strict";

  const HURRY = 1.8;        // 播放中還一直往下捲，就用這個倍數快轉
  const REWIND = 14;        // 往回捲時，每秒最多倒幾秒
  const FADE = 0.4;         // 字幕淡入淡出（秒）
  const SHIFT = 16;         // 字幕位移（px）
  const VEIL_REACH = 0.28;  // 穿雲白霧前後各幾秒
  const VEIL_MAX = 0.6;

  const root = document.documentElement;
  root.classList.add("js");
  const reduced = matchMedia("(prefers-reduced-motion: reduce)");
  const portrait = matchMedia("(orientation: portrait)");
  const connection = navigator.connection;
  const capable = location.protocol !== "file:" && "IntersectionObserver" in window && CSS.supports("height", "1svh");
  let broken = false;
  const allowed = () => capable && !broken && !reduced.matches && !(connection && connection.saveData);
  if (allowed()) root.classList.add("film-live");

  const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));

  function init() {
    const section = document.querySelector(".film");
    if (!section) return;
    const stage = section.querySelector(".film-stage");
    const video = section.querySelector("video");
    const veil = section.querySelector(".film-veil");
    const numbers = (s) => (s || "").split(",").filter((x) => x.trim()).map(Number);
    const last = Number(section.dataset.seconds);
    const veils = numbers(section.dataset.veil);
    const captions = [...section.querySelectorAll(".film-captions > li")].map((el) => ({
      el, from: Number(el.dataset.from), to: Number(el.dataset.to), ink: el.dataset.ink || "navy",
    }));
    const altimeter = buildAltimeter(section);

    let mode = null;
    let pos = 0;             // 目前在第幾秒
    let playing = false;
    let hurried = -1e9;      // 上次往下捲的時間
    let visible = false;
    let skipping = false;    // 點頁內連結跳走時，不攔也不播
    let lastY = window.scrollY;
    let extra = 0;           // 還沒播完時，暫時加長的高度（px）
    let raf = 0;
    let lastTime = 0;
    let sent = -1;
    let active = null;
    let ink = "";

    const put = (el, name, value) => { if (el.style[name] !== value) el.style[name] = value; };
    const emit = (tone) => section.dispatchEvent(new CustomEvent("film:frame", { bubbles: true, detail: { time: pos, ink: tone || "navy", mode } }));

    /* ---------- 捲動位置 ---------- */
    const passed = () => -section.getBoundingClientRect().top;                    // 這一段已經捲過多少
    const span = () => section.offsetHeight - extra - stage.offsetHeight;          // 黏住的距離
    function jump(top) {     // 程式自己捲的，不算讀者捲的
      window.scrollTo({ top, behavior: "instant" });
      lastY = window.scrollY;
    }
    function setExtra(px) {
      if (Math.abs(px - extra) < 1) return;
      extra = px;
      section.style.setProperty("--film-extra", `${px}px`);
    }

    /* ---------- 播放 ---------- */
    function start() {
      if (mode !== "live") return;
      if (!playing) {
        playing = true;
        if (pos >= last - 0.05) { pos = 0; video.currentTime = 0; }
        const p = video.play();
        if (p) p.catch(() => { if (playing) { playing = false; giveUp(); } });
      }
      wake();
    }
    function pause() {
      playing = false;
      video.pause();
    }
    function finish() {      // 播完：收掉加長的高度，捲動位置移到這一段結尾。畫面黏著不動，讀者看不到跳動
      if (!playing) return;
      pause();
      pos = last;
      const p = passed();
      if (p >= 0 && p <= span() + extra) {
        const top = window.scrollY - p + span();
        setExtra(0);
        jump(top);
      }
      wake();
    }
    function giveUp() {
      broken = true;
      apply();
    }

    function tick(now) {
      raf = 0;
      if (mode !== "live") return;
      const dt = lastTime ? Math.min(now - lastTime, 100) / 1000 : 0.016;
      const p = passed(), s = span();
      let moving = playing;
      if (playing) {
        pos = Math.min(video.currentTime, last);
        const rate = now - hurried < 350 ? HURRY : 1;
        if (video.playbackRate !== rate) video.playbackRate = rate;
        if (p > s - 2 * innerHeight) setExtra(Math.max(extra, p - s + 3 * innerHeight));   // 一直捲也停在影片
        if (video.ended || pos >= last - 0.02) finish();
      } else if (!skipping) {
        const goal = Math.min(pos, s > 0 ? clamp(p / s, 0, 1) * last : 0);
        if (pos - goal > 0.02) {               // 往回捲：倒帶
          if (!video.seeking) {
            pos = Math.max(goal, pos - Math.min(REWIND * dt, (pos - goal) * 0.35 + 0.03));
            video.currentTime = pos;
          }
          moving = true;
        }
      }
      if (pos !== sent) { sent = pos; render(); }
      if (moving && visible && !document.hidden) { lastTime = now; raf = requestAnimationFrame(tick); } else lastTime = 0;
    }
    function wake() {
      if (!raf && mode === "live" && visible && !document.hidden) raf = requestAnimationFrame(tick);
    }

    /* ---------- 字幕、高度、白霧 ---------- */
    function render() {
      let tone = "navy";
      let current = null;
      for (const c of captions) {
        if (c.from <= pos) tone = c.ink;       // 沒有字幕的時候沿用前一段的字色
        let o = 0;
        if (pos >= c.from && pos <= c.to) {
          current = c;
          const enter = (pos - c.from) / FADE, leave = c.to >= last ? 1 : (c.to - pos) / FADE;
          o = clamp(Math.min(enter, leave), 0, 1);
          put(c.el, "transform", `translate3d(0,${((1 - o) * (enter < leave ? SHIFT : -SHIFT)).toFixed(1)}px,0)`);
        }
        put(c.el, "opacity", o.toFixed(3));
      }
      if (current !== active) {
        if (active) active.el.classList.remove("is-active");
        if (current) current.el.classList.add("is-active");
        active = current;
      }
      const reach = veils.reduce((m, v) => Math.max(m, 1 - Math.abs(pos - v) / VEIL_REACH), 0);
      put(veil, "opacity", (reach * reach * (3 - 2 * reach) * VEIL_MAX).toFixed(3));
      if (reach > 0.4) tone = "navy";          // 霧裡白字看不見
      if (tone !== ink) stage.dataset.ink = ink = tone;
      if (altimeter) altimeter(pos, put);
      emit(tone);
    }

    /* ---------- 影片版和靜態版 ---------- */
    function apply() {
      const want = allowed() ? "live" : "static";
      if (want !== mode) {
        mode = want;
        section.dataset.mode = mode;
        root.classList.toggle("film-live", mode === "live");
        if (mode === "static") {
          pause();
          setExtra(0);
          video.removeAttribute("src");
          for (const c of captions) { c.el.style.opacity = c.el.style.transform = ""; c.el.classList.remove("is-active"); }
          active = null;
          pos = 0;
          delete stage.dataset.ink;
          emit("navy");
        }
      }
      if (mode === "live") {
        const src = portrait.matches ? video.dataset.portrait : video.dataset.landscape;
        if (video.getAttribute("src") !== src) {
          const at = pos, was = playing;
          pause();
          stage.classList.remove("is-drawn");
          video.src = src;
          video.load();
          if (at) video.currentTime = at;
          if (was) start();
        }
        sent = -1;
        wake();
      }
    }
    video.addEventListener("loadeddata", () => stage.classList.add("is-drawn"));
    video.addEventListener("ended", finish);
    video.addEventListener("error", () => { if (mode === "live" && video.getAttribute("src")) giveUp(); });
    video.addEventListener("seeked", wake);

    /* ---------- 讀者的操作 ---------- */
    addEventListener("scroll", () => {
      const y = window.scrollY, delta = y - lastY;
      lastY = y;
      if (mode !== "live" || !visible || skipping || !delta) return;
      const p = passed(), s = span();
      if (delta > 0 && p > 0 && p - delta < s + extra && pos < last) { hurried = performance.now(); start(); }
      else if (delta < 0 && playing) {
        pause();                               // 開始往回捲：先把捲動位置對到目前這一秒
        setExtra(0);
        jump(y - p + (pos / last) * span() + delta);
      }
      wake();
    }, { passive: true });

    document.addEventListener("click", (e) => {
      const link = e.target.closest && e.target.closest('a[href^="#"]');
      if (!link || mode !== "live") return;
      if (link.hasAttribute("data-play")) {
        e.preventDefault();
        const p = passed();
        if (p < 4 || p > span()) jump(window.scrollY - p + 4);
        start();
        return;
      }
      // 跳走時會經過影片的話就直接到，不要讓整段影片一閃而過
      const target = document.getElementById(link.hash.slice(1));
      if (!target || (section.getBoundingClientRect().bottom <= 0 && target !== section)) return;
      e.preventDefault();
      pause();
      skipping = true;
      setExtra(0);
      history.pushState(null, "", link.hash);
      const smooth = root.style.scrollBehavior;
      root.style.scrollBehavior = "auto";
      target.scrollIntoView();
      target.setAttribute("tabindex", "-1");
      target.focus({ preventScroll: true });
      pos = target === section ? 0 : last;
      video.currentTime = pos ? last - 0.05 : 0;
      sent = -1;
      render();
      setTimeout(() => { root.style.scrollBehavior = smooth; skipping = false; lastY = window.scrollY; }, 120);
    }, true);

    // 開場的字淡出後又用鍵盤走回去：帶回開頭
    section.addEventListener("focusin", (e) => {
      if (mode !== "live" || pos < 0.8 || !e.target.closest(".film-intro")) return;
      pause();
      pos = 0;
      video.currentTime = 0;
      setExtra(0);
      jump(window.scrollY - passed());
      sent = -1;
      wake();
    });

    reduced.addEventListener("change", apply);
    portrait.addEventListener("change", apply);
    if (connection && connection.addEventListener) connection.addEventListener("change", apply);
    document.addEventListener("visibilitychange", () => {
      if (document.hidden) video.pause();
      else if (playing) video.play().catch(() => {});
      wake();
    });
    new IntersectionObserver((entries) => {
      visible = entries[entries.length - 1].isIntersecting;
      if (visible) { lastY = window.scrollY; wake(); return; }
      if (mode !== "live") return;
      pause();                                 // 離開畫面：停在頭或尾
      pos = passed() > 0 ? last : 0;
      video.currentTime = pos ? last - 0.05 : 0;
      sent = -1;
      render();
    }).observe(section);

    apply();
  }

  /* 高度計：回傳更新函式 (秒, 寫入函式) */
  function buildAltimeter(section) {
    const host = section.querySelector(".film-altimeter");
    const points = (section.dataset.altitude || "").split(",").map((s) => s.split(":").map(Number)).filter((p) => p.length === 2);
    if (!host || points.length < 2) return null;
    const make = (cls, parent) => {
      const el = document.createElement("span");
      el.className = cls;
      parent.append(el);
      return el;
    };
    const top = Math.max(...points.map((p) => p[1])) || 1;
    const format = (n) => n.toLocaleString("en-US");
    const width = format(Math.round(top / 10) * 10).length;
    host.textContent = "";
    const value = make("film-alt-value", host);
    const digits = make("film-alt-digits", value);
    const cells = Array.from({ length: width }, (_, i) => {
      const comma = (width - i) % 4 === 0;
      const cell = make(comma ? "film-alt-digit film-alt-comma" : "film-alt-digit", digits);
      const strip = make("", cell);
      strip.textContent = comma ? "," : "0\n1\n2\n3\n4\n5\n6\n7\n8\n9";
      return { cell, strip, comma };
    });
    make("film-alt-unit", value).textContent = host.dataset.unit || "公尺";
    const rider = make("film-alt-rider", make("film-alt-track", host));

    return (pos, put) => {
      let k = 1;
      while (k < points.length - 1 && pos > points[k][0]) k++;
      const [f0, a0] = points[k - 1], [f1, a1] = points[k];
      const metres = a0 + (a1 - a0) * clamp((pos - f0) / (f1 - f0 || 1), 0, 1);
      const text = format(Math.round(metres / 10) * 10).padStart(width);
      cells.forEach(({ cell, strip, comma }, i) => {
        put(cell, "opacity", text[i] === " " ? "0" : "1");
        if (!comma && text[i] !== " ") put(strip, "transform", `translate3d(0,${-10 * text[i]}%,0)`);
      });
      put(rider, "transform", `translate3d(0,${(-100 * metres / top).toFixed(2)}%,0)`);
    };
  }

  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", init);
  else init();
})();
