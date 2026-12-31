(() => {
  const $ = (s, el = document) => el.querySelector(s);
  const $$ = (s, el = document) => [...el.querySelectorAll(s)];
  document.documentElement.classList.add("js");

  // 手機選單
  const menu = $(".menu-button");
  const nav = $("#site-nav");
  const setMenu = (open) => {
    menu.setAttribute("aria-expanded", String(open));
    nav.classList.toggle("is-open", open);
  };
  menu.addEventListener("click", () => setMenu(menu.getAttribute("aria-expanded") !== "true"));
  nav.addEventListener("click", (e) => e.target.closest("a") && setMenu(false));
  document.addEventListener("keydown", (e) => {
    if (e.key === "Escape" && nav.classList.contains("is-open")) {
      setMenu(false);
      menu.focus();
    }
  });

  // 飛行：捲到哪一步就換哪一幕
  const flight = $("#flight");
  const steps = $$(".flight-steps li");
  if ("IntersectionObserver" in window) {
    const seen = new IntersectionObserver((entries) => {
      entries.forEach((en) => {
        if (en.isIntersecting) flight.dataset.step = String(steps.indexOf(en.target));
      });
    }, { rootMargin: "-50% 0px -50% 0px" });
    steps.forEach((s) => seen.observe(s));
  }

  // 火箭分段
  const view = $(".side-view");
  const buttons = $$("[data-seg]");
  const details = $$("[data-detail]");
  const openSeg = (id) => {
    view.dataset.open = id;
    buttons.forEach((b) => b.setAttribute("aria-pressed", String(b.dataset.seg === id)));
    details.forEach((d) => { d.hidden = d.dataset.detail !== id; });
  };
  buttons.forEach((b) => b.addEventListener("click", () => openSeg(b.dataset.seg)));
  openSeg("2");

  // 賽程：過了截止日標成完成
  const today = new Date();
  const items = $$(".dates li");
  items.forEach((li) => {
    if (today > new Date(`${li.dataset.end}T23:59:59+08:00`)) li.classList.add("is-done");
  });
  const next = items.find((li) => !li.classList.contains("is-done"));
  if (next) next.classList.add("is-next");

  // 公司名稱試印
  const input = $("#company");
  const name = $(".try-name");
  const mail = $("#partner-mail");
  const base = "mailto:rocafarocket@gmail.com?subject=";
  input.addEventListener("input", () => {
    const v = input.value.trim();
    name.textContent = v || "你的公司";
    mail.href = base + encodeURIComponent(v ? `RAPTOR 合作洽詢：${v}` : "RAPTOR 合作洽詢");
  });
  $(".try-form").addEventListener("submit", (e) => e.preventDefault());
})();
