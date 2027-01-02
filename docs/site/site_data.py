"""讀取並檢查 docs/site/data/ 的五組資料檔和任務狀態樹。格式錯誤會列出檔名、項目和原因。"""
from __future__ import annotations

import datetime as dt
import json
import pathlib
import re

DATA_DIR = pathlib.Path(__file__).resolve().parent / "data"
GROUP_FILES = {
    "av": "avionics.json",
    "rec": "recovery.json",
    "str": "structure.json",
    "pr": "public.json",
    "se": "systems.json",
}
REPO_KEYS = {
    "av": "AllenXiao1230/rocket-2027-avionics",
    "str": "skskj1/structure-team",
    "rec": "pohan511/ROCAFA-Recycle-",
}
STATUSES = ("設計中", "製作中", "測試中", "完成")
STAGES = ("PDR", "CDR", "FRR")
LINK_TYPES = ("影響", "連接")
PAGES = {
    "avsys", "power", "ic", "fsm", "firmware", "checklist", "adrs",
    "glossary", "library", "competition", "parent", "recovery",
}
REQUIRED = ("id", "name", "owner", "status", "summary")
LIST_FIELDS = ("stage", "specs", "issues", "tests", "todos", "docs", "pages", "links")
ID_RE = re.compile(r"^[a-z0-9-]+$")
ISSUE_RE = re.compile(r"^(av|str|rec)#\d+$")


def _is_date(value: object) -> bool:
    try:
        return isinstance(value, str) and dt.date.fromisoformat(value).isoformat() == value
    except ValueError:
        return False


def _is_text(value: object) -> bool:
    return isinstance(value, str) and bool(value.strip())


def _check_item(item: dict, where: str, errors: list[str]) -> None:
    for key in REQUIRED:
        if not _is_text(item.get(key)):
            errors.append(f"{where}：缺少 {key}")
    for key in LIST_FIELDS:
        if not isinstance(item.get(key, []), list):
            errors.append(f"{where}：{key} 要用 [ ] 包起來")
            return
    if _is_text(item.get("id")) and not ID_RE.match(item["id"]):
        errors.append(f"{where}：id 只能用小寫英文、數字和 -")
    if item.get("status") not in STATUSES:
        errors.append(f"{where}：status 只能填 {'、'.join(STATUSES)}")
    if not isinstance(item.get("blocked", ""), str):
        errors.append(f"{where}：blocked 要填卡住的原因，沒有就留空字串")
    if item.get("checked") and not _is_date(item["checked"]):
        errors.append(f"{where}：checked 要寫成 2027-01-07 這種格式")
    for stage in item.get("stage", []):
        if stage not in STAGES:
            errors.append(f"{where}：stage 只能填 {'、'.join(STAGES)}")
    for page in item.get("pages", []):
        if page not in PAGES:
            errors.append(f"{where}：沒有「{page}」這個章節")
    for ref in item.get("issues", []):
        if not (isinstance(ref, str) and ISSUE_RE.match(ref)):
            errors.append(f"{where}：Issue 要寫成 av#30、str#16 或 rec#8")
    for pair in item.get("specs", []):
        if not (isinstance(pair, list) and len(pair) == 2 and all(_is_text(x) for x in pair)):
            errors.append(f"{where}：specs 每一筆要有名稱和內容兩格")
    for pair in item.get("docs", []):
        if not (isinstance(pair, list) and len(pair) == 2 and _is_text(pair[0])
                and isinstance(pair[1], str) and pair[1].startswith("https://")):
            errors.append(f"{where}：docs 每一筆要有名稱和 https:// 開頭的網址")
    for test in item.get("tests", []):
        if not (isinstance(test, dict) and _is_text(test.get("id")) and _is_text(test.get("name"))):
            errors.append(f"{where}：測試要有 id 和 name")
        elif test.get("date") is not None and not _is_date(test["date"]):
            errors.append(f"{where}：{test['id']} 的日期要寫成 2027-01-07，沒定就填 null")
    for todo in item.get("todos", []):
        if not (isinstance(todo, dict) and _is_text(todo.get("text")) and _is_text(todo.get("owner"))):
            errors.append(f"{where}：待辦要有 text 和 owner")
        elif todo.get("due") is not None and not _is_date(todo["due"]):
            errors.append(f"{where}：待辦「{todo['text']}」的 due 要寫成 2027-01-07，沒定就填 null")


def load_team() -> tuple[dict, list[str]]:
    """團隊頁：data/team.json。照片放 assets/people/，這裡只檢查格式"""
    path, errors = DATA_DIR / "team.json", []
    try:
        team = json.loads(path.read_text(encoding="utf-8"))
        members = [("指導教官", team["teacher"])] + [(g["key"], m) for g in team["groups"] for m in g["members"]]
    except (OSError, ValueError, KeyError, TypeError) as error:
        return {}, [f"team.json：讀不到或格式不對（{error}）"]
    for g in team["groups"]:
        if not _is_text(g.get("name")) or not isinstance(g.get("use"), str) or not isinstance(g.get("intro"), list) or not all(_is_text(x) for x in g["intro"]):
            errors.append(f"team.json {g['key']}：name、use 要填文字，intro 要寫成 [\"第一段\", \"第二段\"]")
    for group, m in members:
        where = f"team.json {group} {m.get('name') or '沒有姓名'}"
        for key in ("name", "role", "dept", "about", "skills", "photo"):
            if not isinstance(m.get(key), str):
                errors.append(f"{where}：{key} 要填文字，沒有就留空字串")
        if not isinstance(m.get("history"), list) or not all(_is_text(x) for x in m["history"]):
            errors.append(f'{where}：history 要寫成 ["經歷一", "經歷二"]')
        links = m.get("links")
        if not isinstance(links, list) or not all(isinstance(x, list) and len(x) == 2 and _is_text(x[0]) and str(x[1]).startswith("https://") for x in links):
            errors.append(f'{where}：links 要寫成 [["IG", "https://..."]]')
        if m.get("photo") and not (DATA_DIR.parent / "assets" / "people" / m["photo"]).is_file():
            errors.append(f"{where}：找不到照片 assets/people/{m['photo']}")
    return team, errors


def load_mission(groups: list[dict], data_dir: pathlib.Path = DATA_DIR) -> tuple[dict, list[str]]:
    """任務狀態樹。回傳（資料、錯誤訊息）。"""
    name = "mission.json"
    try:
        data = json.loads((data_dir / name).read_text(encoding="utf-8"))
    except (FileNotFoundError, json.JSONDecodeError) as exc:
        return {}, [f"{name}：讀不到或格式錯誤（{exc}）"]
    ids = {item.get("id") for group in groups for item in group["items"]}
    errors = [f"{name}：缺少 {key}" for key in ("steps", "outcomes", "faults", "curves", "station") if not data.get(key)]
    for fault in data.get("faults", []):
        where = f"{name}「{fault.get('name')}」"
        if not _is_text(fault.get("name")) or not _is_text(fault.get("text")):
            errors.append(f"{where}：要有 name 和 text")
        if fault.get("step") not in data.get("steps", []):
            errors.append(f"{where}：step 不在 steps 裡")
        if not fault.get("out") or any(o not in data.get("outcomes", []) for o in fault["out"]):
            errors.append(f"{where}：out 不在 outcomes 裡")
        for ref in fault.get("items", []):
            if ref not in ids:
                errors.append(f"{where}：找不到項目「{ref}」")
    return data, errors


def load_groups(data_dir: pathlib.Path = DATA_DIR) -> tuple[list[dict], list[dict], list[str]]:
    """回傳（五組資料、人員、錯誤訊息）。"""
    groups: list[dict] = []
    errors: list[str] = []
    owner_file: dict[str, str] = {}

    def read(name: str) -> object:
        try:
            return json.loads((data_dir / name).read_text(encoding="utf-8"))
        except FileNotFoundError:
            errors.append(f"{name}：找不到檔案")
        except json.JSONDecodeError as exc:
            errors.append(f"{name}：第 {exc.lineno} 行附近格式錯誤，常見是少了逗號或引號")
        return None

    for key, name in GROUP_FILES.items():
        group = read(name)
        if group is None:
            continue
        if not isinstance(group, dict) or not isinstance(group.get("items"), list):
            errors.append(f"{name}：最外層要有 items 清單")
            continue
        for field in ("group", "full", "lead", "scope"):
            if not _is_text(group.get(field)):
                errors.append(f"{name}：缺少 {field}")
        for index, item in enumerate(group["items"], 1):
            if not isinstance(item, dict):
                errors.append(f"{name} 第 {index} 項：格式錯誤")
                continue
            where = f"{name}「{item.get('name') or f'第 {index} 項'}」"
            _check_item(item, where, errors)
            item_id = item.get("id")
            if _is_text(item_id):
                if item_id in owner_file:
                    errors.append(f"{where}：id「{item_id}」跟 {owner_file[item_id]} 重複")
                owner_file[item_id] = name
        groups.append({"key": key, "file": name, **group})

    for group in groups:
        for item in group["items"]:
            if not isinstance(item, dict) or not isinstance(item.get("links", []), list):
                continue
            where = f"{group['file']}「{item.get('name')}」"
            for link in item.get("links", []):
                if not isinstance(link, dict):
                    errors.append(f"{where}：links 格式錯誤")
                    continue
                if link.get("to") not in owner_file:
                    errors.append(f"{where}：links 指到不存在的項目「{link.get('to')}」")
                elif link["to"] == item.get("id"):
                    errors.append(f"{where}：links 不可以指到自己")
                if link.get("type") not in LINK_TYPES:
                    errors.append(f"{where}：links 的 type 只能填 {'、'.join(LINK_TYPES)}")
                if not _is_text(link.get("why")) or not _is_text(link.get("src")):
                    errors.append(f"{where}：links 要寫 why（理由）和 src（出處）")
        for segment in group.get("segments", []):
            for ref in segment.get("items", []):
                if ref not in owner_file:
                    errors.append(f"{group['file']}「{segment.get('name')}」：找不到項目「{ref}」")
        for milestone in group.get("milestones", []):
            if not (_is_date(milestone.get("start")) and _is_date(milestone.get("end"))):
                errors.append(f"{group['file']}「{milestone.get('name')}」：start、end 要寫成 2027-01-07")

    people = read("people.json")
    if people is not None and not isinstance(people, list):
        errors.append("people.json：最外層要用 [ ]")
    return groups, people if isinstance(people, list) else [], errors
