"""團隊頁的內容。手冊站現在用它，補完以後官網也用同一份，所以兩邊長得一樣。

資料在 data/team.json，樣式在官網的 website/assets/css/pages.css（.team-top、.crew、.person）。
draft=True 會在每個人下面列出還可以補什麼，只給隊內看。撰寫：◆CC（鄭子傑）2027-01-02
"""
from __future__ import annotations

import re
from html import escape

FACE = '<svg viewBox="0 0 120 150" aria-hidden="true"><circle cx="60" cy="58" r="23"/><path d="M14 150c0-31 20-52 46-52s46 21 46 52z"/></svg>'
FIELDS = (("about", "自我介紹"), ("history", "經歷"), ("skills", "專長"), ("dept", "系別"), ("photo", "照片"), ("links", "連結"))


def lacks(m: dict) -> list[str]:
    return [name for key, name in FIELDS if not m[key] or (key == "history" and any("待補" in h for h in m[key]))]


def person(m: dict, photo, draft: bool, teacher: bool = False) -> str:
    e = escape
    pic = f'<img src="{e(photo(m["photo"]))}" alt="{e(m["name"])}" width="480" height="600">' if m["photo"] else FACE
    rows = [("自我介紹", m["about"] and f'<p>{e(m["about"])}</p>'),
            ("經歷", m["history"] and "<ul>" + "".join(f"<li>{e(h)}</li>" for h in m["history"]) + "</ul>"),
            ("專長", m["skills"] and f'<p>{e(m["skills"])}</p>'),
            ("連結", m["links"] and '<p class="person-links">' + "".join(f'<a href="{e(u)}" target="_blank" rel="noopener">{e(n)}</a>' for n, u in m["links"]) + "</p>")]
    dl = "".join(f"<div><dt>{t}</dt><dd>{b}</dd></div>" for t, b in rows if b)
    note = ""
    if draft:
        need = lacks(m)
        note = "介紹等隊長問過教官再補" if teacher else need and "還可以補：" + "、".join(need)
    return (f'<li class="person"><div class="face">{pic}</div><div class="person-id"><h3>{e(m["name"])}</h3>'
            + "".join(f"<p>{e(x)}</p>" for x in (m["role"], m["dept"]) if x) + '</div><div class="person-more">'
            + (f"<dl>{dl}</dl>" if dl else "") + (f'<p class="person-wait">{note}</p>' if note else "") + "</div></li>")


def render(team: dict, photo, draft: bool = False) -> str:
    """photo：檔名 → 圖片網址"""
    def crew(i: int, name: str, intro: list[str], use: str, members: list[dict], teacher: bool = False) -> str:
        return (f'<section class="crew" aria-labelledby="crew-{i}"><div class="crew-text"><h2 id="crew-{i}">{escape(name)}</h2>'
                + "".join(f"<p>{escape(p)}</p>" for p in intro) + (f'<p class="crew-use"><b>用到的專長</b>{escape(use)}</p>' if use else "")
                + f'</div><ul class="crew-list">{"".join(person(m, photo, draft, teacher) for m in members)}</ul></section>')
    count = sum(len(g["members"]) for g in team["groups"])
    return (f'<section class="team-top" aria-labelledby="team-title"><h1 id="team-title">團隊成員</h1>'
            f'<p>{count} 位空軍官校學生分成五組，由{escape(team["teacher"]["name"])}{escape(team["teacher"]["role"])}指導。</p></section>\n<div class="crews">\n'
            + "\n".join([crew(0, "指導教官", [], "", [team["teacher"]], True)]
                        + [crew(i, g["name"], g["intro"], g["use"], g["members"]) for i, g in enumerate(team["groups"], 1)]) + "\n</div>")


def one(pattern: str, new, text: str) -> str:
    out, n = re.subn(pattern, new, text, flags=re.S)
    if n != 1:
        raise ValueError(f"官網 website/flight.html 的寫法變了，找不到或找到 {n} 個：{pattern}")
    return out


def official(page: str, body: str, site: str, font: str) -> str:
    """借官網一頁的頁首、頁尾，把中間換成團隊頁。選單的連結開新分頁到官網，團隊這一項就是目前這頁"""
    page = one(r"<title>.*?</title>", "<title>團隊｜RAPTOR</title>", page)
    page = one(r'(<main id="main">).*?(</main>)', lambda m: f"{m[1]}\n{body}\n{m[2]}", page)
    page = one(r'<a class="skip".*?</a>\n?', "", page)
    page = one(r'<link rel="preload"[^>]*>\n?', "", page)
    page = one(r' aria-current="?page"?', "", page)
    page = one(r'( *<a class="nav-top nav-cta")', r'    <a class="nav-top" aria-current="page">團隊</a>\n\1', page)
    page = re.sub(r'<script src="assets/js/pages\.js[^>]*></script>\n?', "", page)
    # 字型不能跨網站拿，所以把這一頁用到的字另外嵌進來；放在官網樣式後面才會蓋過去
    page = one(r"</head>", lambda _: f'<style>@font-face{{font-family:"Noto Sans TC Site";src:url("{font}") format("woff");font-weight:100 900}}</style>\n</head>', page)
    return one(r'<meta charset="UTF-8">', lambda m: f'{m[0]}\n<base href="{site}" target="_blank">', page)
