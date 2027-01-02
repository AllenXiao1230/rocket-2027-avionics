#!/usr/bin/env python3
"""Build the complete offline Rocket 2027 interactive portal from live repo files.

Zero third-party dependencies. Reads:
  - CONTEXT.md
  - docs/adr/*.md
  - Document/*.md
  - docs/hardware/*.md, docs/research/*.md, docs/*.md
  - PCB/datasheet/*.pdf, BOM/*, Rocket_gerber/*
  - code/protocol/schema/*.json, code/firmware/*
  - docs/site/data/*.json (五組資料，格式錯誤會停止建置)
  - docs/site/data/mission.json、docs/site/mission/* (任務狀態樹)
  - docs/site/assets/* (圖和字型，嵌進網頁，離線也能看)
  - docs/site/issues_snapshot.json (由 fetch_issues.py 更新)

Outputs:
  - docs/site/dist/index.html
  - docs/rocket_2027_overview.html

只檢查五組資料、不產生網頁：python3 docs/site/build.py --check
"""
from __future__ import annotations

import base64
import datetime as dt
import json
import pathlib
import re
import subprocess
import sys

import team_page
from site_data import load_groups, load_mission, load_team

ROOT = pathlib.Path(__file__).resolve().parents[2]
SITE_DIR = ROOT / "docs" / "site"
WEBSITE = "https://raptor.studioxuan.qzz.io/"
TEMPLATE = SITE_DIR / "template.html"
DIST_HTML = SITE_DIR / "dist" / "index.html"
OVERVIEW_HTML = ROOT / "docs" / "rocket_2027_overview.html"
ISSUES_JSON = SITE_DIR / "issues_snapshot.json"
PARENT_JSON = SITE_DIR / "parent_snapshot.json"


def git_info() -> dict:
    try:
        sha = subprocess.check_output(
            ["git", "-C", str(ROOT), "rev-parse", "--short", "HEAD"],
            text=True,
            stderr=subprocess.DEVNULL,
        ).strip()
        date = subprocess.check_output(
            ["git", "-C", str(ROOT), "log", "-1", "--format=%cs"],
            text=True,
            stderr=subprocess.DEVNULL,
        ).strip()
        return {"sha": sha, "date": date}
    except Exception:
        return {"sha": "local", "date": dt.date.today().isoformat()}


def parse_adrs() -> list[dict]:
    items = []
    adr_dir = ROOT / "docs" / "adr"
    if not adr_dir.exists():
        return items
    for p in sorted(adr_dir.glob("*.md")):
        text = p.read_text(encoding="utf-8", errors="replace").strip()
        m = re.match(r"^(\d+)-", p.name)
        num = m.group(1) if m else p.stem
        title = ""
        body_lines = []
        for line in text.splitlines():
            if not title and line.startswith("# "):
                title = line[2:].strip()
            else:
                body_lines.append(line)
        body = "\n".join(body_lines).strip()
        status = "有效"
        low = text.lower()
        if "superseded" in low or "已被" in text or "取代" in text[:180]:
            status = "已取代/修訂"
        elif "tbd" in low:
            status = "含 TBD"
        items.append({
            "num": f"ADR-{num}",
            "file": p.relative_to(ROOT).as_posix(),
            "title": title or p.stem,
            "status": status,
            "body": body[:2400],
        })
    return items


def parse_context() -> list[dict]:
    p = ROOT / "CONTEXT.md"
    if not p.exists():
        return []
    text = p.read_text(encoding="utf-8", errors="replace")
    items = []
    section = "一般"
    cur = None
    for raw in text.splitlines():
        line = raw.strip()
        if line.startswith("## "):
            section = line[3:].strip()
            if cur:
                items.append(cur)
                cur = None
        elif re.match(r"^\*\*(.+?)\*\*:?$", line):
            if cur:
                items.append(cur)
            term = re.match(r"^\*\*(.+?)\*\*:?$", line).group(1).strip()
            cur = {"section": section, "term": term, "def": "", "avoid": ""}
        elif line.startswith("_Avoid_:") and cur is not None:
            cur["avoid"] = line.replace("_Avoid_:", "", 1).strip()
        elif line and cur is not None:
            cur["def"] = (cur["def"] + " " + line).strip()
    if cur:
        items.append(cur)
    return items


def list_files(rel_dir: str, pattern: str = "*", recursive: bool = False) -> list[dict]:
    d = ROOT / rel_dir
    if not d.exists():
        return []
    it = d.rglob(pattern) if recursive else d.glob(pattern)
    out = []
    for p in sorted(it):
        if p.is_file() and not p.name.startswith("."):
            out.append({
                "name": p.relative_to(d).as_posix(),
                "path": p.relative_to(ROOT).as_posix(),
                "size_kb": round(p.stat().st_size / 1024, 1),
            })
    return out


def parse_schemas() -> list[dict]:
    out = []
    sdir = ROOT / "code" / "protocol" / "schema"
    if not sdir.exists():
        return out
    for p in sorted(sdir.glob("*.json")):
        try:
            data = json.loads(p.read_text(encoding="utf-8"))
        except Exception:
            data = {}
        out.append({
            "name": p.name,
            "path": p.relative_to(ROOT).as_posix(),
            "frame_length": data.get("frame_length"),
            "version": data.get("version") or data.get("schema_version"),
            "title": data.get("title") or data.get("description", ""),
            "field_count": len(data.get("fields", [])) if isinstance(data.get("fields"), list) else None,
        })
    return out


def parse_firmware_modules() -> list[dict]:
    out = []
    fdir = ROOT / "code" / "firmware"
    if not fdir.exists():
        return out
    for p in sorted(fdir.iterdir()):
        if p.is_dir() and not p.name.startswith("."):
            src_count = sum(1 for f in p.rglob("*") if f.is_file() and f.suffix in (".cpp", ".c", ".h", ".hpp") and ".pio" not in f.parts)
            pio = (p / "platformio.ini").exists()
            out.append({"name": p.name, "files": src_count, "has_pio": pio})
    return out


def load_issues() -> dict:
    if not ISSUES_JSON.exists():
        return {"fetched_at": "", "issues": []}
    return json.loads(ISSUES_JSON.read_text(encoding="utf-8"))


def load_parent() -> dict:
    if not PARENT_JSON.exists():
        return {"meta": {}, "roadmap": []}
    return json.loads(PARENT_JSON.read_text(encoding="utf-8"))


def collect_docs() -> list[dict]:
    groups = [
        ("競賽文件 (Document/)", "Document", "*.md", False),
        ("硬體文件 (docs/hardware/)", "docs/hardware", "*.md", False),
        ("研究報告 (docs/research/)", "docs/research", "*.md", False),
        ("架構規劃 (docs/)", "docs", "*.md", False),
    ]
    out = []
    for label, rel, pat, rec in groups:
        for f in list_files(rel, pat, rec):
            p = ROOT / f["path"]
            title = f["name"]
            for line in p.read_text(encoding="utf-8", errors="replace").splitlines()[:10]:
                if line.startswith("# "):
                    title = line[2:].strip()
                    break
            out.append({"group": label, "title": title, "path": f["path"], "size_kb": f["size_kb"]})
    return out


def embed_assets(html: str) -> str:
    """把範本裡的 "assets/檔名" 換成 data URI，輸出維持單一檔案。"""
    mime = {".webp": "image/webp", ".png": "image/png", ".woff2": "font/woff2"}

    def data_uri(m: re.Match) -> str:
        p = SITE_DIR / "assets" / m.group(1)
        return f'"data:{mime[p.suffix]};base64,{base64.b64encode(p.read_bytes()).decode()}"'

    return re.sub(r'"assets/([\w.-]+)"', data_uri, html)


def team_srcdoc(team: dict) -> str:
    """團隊頁：用官網 website/ 的頁首、頁尾和樣式組成，之後整頁搬到官網就能用"""
    def uri(path: pathlib.Path, kind: str) -> str:
        return f"data:{kind};base64," + base64.b64encode(path.read_bytes()).decode()
    photo = lambda name: uri(SITE_DIR / "assets" / "people" / name, "image/" + name.rsplit(".", 1)[1].replace("jpg", "jpeg"))
    page = (ROOT / "website" / "flight.html").read_text(encoding="utf-8")
    return team_page.official(page, team_page.render(team, photo, draft=True), WEBSITE, uri(SITE_DIR / "assets" / "team-font.woff", "font/woff"))


def main() -> int:
    groups, people, errors = load_groups()
    mission, mission_errors = load_mission(groups)
    team, team_errors = load_team()
    errors += mission_errors + team_errors
    if errors:
        print("資料有錯，網頁沒有更新：", file=sys.stderr)
        for message in errors:
            print(f"  - {message}", file=sys.stderr)
        return 1
    if "--check" in sys.argv[1:]:
        print(f"五組資料檢查通過，共 {sum(len(g['items']) for g in groups)} 項")
        return 0

    if not TEMPLATE.exists():
        print(f"ERROR: missing template {TEMPLATE}", file=sys.stderr)
        return 1

    snapshot = load_issues()
    payload = {
        "meta": {
            **git_info(),
            "built_at": dt.datetime.now().strftime("%Y-%m-%d %H:%M"),
            "repo": "AllenXiao1230/rocket-2027-avionics",
        },
        "adrs": parse_adrs(),
        "glossary": parse_context(),
        "docs": collect_docs(),
        "datasheets": list_files("PCB/datasheet", "*.pdf", False),
        "bom": list_files("BOM", "*", False),
        "gerber": list_files("Rocket_gerber", "*", True),
        "schemas": parse_schemas(),
        "firmware": parse_firmware_modules(),
        "issues": snapshot["issues"],
        "issues_at": snapshot["fetched_at"],
        "groups": groups,
        "people": people,
        "team": team_srcdoc(team),
        "parent": load_parent(),
        "mission": mission,
    }

    tpl = TEMPLATE.read_text(encoding="utf-8")
    # Issue 標題是外部輸入，跳脫 < 才不會提早結束 <script>
    data_json = json.dumps(payload, ensure_ascii=False).replace("<", "\\u003c")
    marker = "/*__ROCKET_DATA__*/"
    if marker not in tpl:
        print(f"ERROR: marker {marker} missing in template", file=sys.stderr)
        return 1

    for mark, name in (("/*__MISSION_CSS__*/", "tree.css"), ("<!--__MISSION_HTML__-->", "tree.html"), ("/*__MISSION_JS__*/", "tree.js")):
        if tpl.count(mark) != 1:
            print(f"ERROR: marker {mark} missing in template", file=sys.stderr)
            return 1
        tpl = tpl.replace(mark, (SITE_DIR / "mission" / name).read_text(encoding="utf-8").strip())
    html = embed_assets(tpl).replace(marker, f"window.__ROCKET_DATA__ = {data_json};", 1)
    DIST_HTML.parent.mkdir(parents=True, exist_ok=True)
    DIST_HTML.write_text(html, encoding="utf-8", newline="\n")
    OVERVIEW_HTML.write_text(html, encoding="utf-8", newline="\n")
    print(
        f"Built {DIST_HTML.relative_to(ROOT)} ({len(html):,} B) | "
        f"ADRs={len(payload['adrs'])} glossary={len(payload['glossary'])} "
        f"docs={len(payload['docs'])} PDFs={len(payload['datasheets'])} issues={len(payload['issues'])}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
