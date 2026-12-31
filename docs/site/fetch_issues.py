#!/usr/bin/env python3
"""抓三個公開庫的 GitHub Issue，更新 issues_snapshot.json。

只存標題、編號、狀態、指派人、期限、網址和更新時間，不存內文。
結構、回收已結案又沒有項目引用的 Issue 不存。
期限取內文裡第一行「期限：2027-01-07」，沒有這一行就是未定。
有設 GITHUB_TOKEN 會拿來用，沒設也能抓公開庫。任何一個庫抓失敗，就保留原本的快照。
"""
from __future__ import annotations

import datetime as dt
import json
import os
import pathlib
import re
import sys
import urllib.error
import urllib.request

from site_data import REPO_KEYS, load_groups

OUT = pathlib.Path(__file__).resolve().parent / "issues_snapshot.json"
DUE_RE = re.compile(r"^[\s>*]*期限[：:]\s*(\d{4}-\d{2}-\d{2})[\s*]*$", re.M)


def parse_due(body: str | None) -> str | None:
    match = DUE_RE.search(body or "")
    if not match:
        return None
    try:
        return dt.date.fromisoformat(match.group(1)).isoformat()
    except ValueError:
        return None


def get_page(repo: str, page: int) -> list[dict]:
    request = urllib.request.Request(
        f"https://api.github.com/repos/{repo}/issues?state=all&per_page=100&page={page}",
        headers={"Accept": "application/vnd.github+json", "User-Agent": "raptor-handbook"},
    )
    if os.environ.get("GITHUB_TOKEN"):
        request.add_header("Authorization", f"Bearer {os.environ['GITHUB_TOKEN']}")
    with urllib.request.urlopen(request, timeout=30) as response:
        return json.load(response)


def fetch_repo(key: str, repo: str) -> list[dict]:
    issues: list[dict] = []
    page = 1
    while True:
        rows = get_page(repo, page)
        for row in rows:
            if "pull_request" in row:
                continue
            issues.append({
                "key": f"{key}#{row['number']}",
                "repo": key,
                "number": row["number"],
                "title": row["title"],
                "state": row["state"].upper(),
                "assignees": [a["login"] for a in row.get("assignees") or []],
                "due": parse_due(row.get("body")),
                "url": row["html_url"],
                "updatedAt": row["updated_at"],
            })
        if len(rows) < 100:
            return issues
        page += 1


def main() -> int:
    issues: list[dict] = []
    for key, repo in REPO_KEYS.items():
        try:
            issues += fetch_repo(key, repo)
        except (urllib.error.URLError, TimeoutError, ValueError, KeyError) as exc:
            print(f"抓不到 {repo}：{exc}。保留原本的快照。", file=sys.stderr)
            return 1
    used = {ref for group in load_groups()[0] for item in group["items"] for ref in item.get("issues", [])}
    issues = [i for i in issues if i["repo"] == "av" or i["state"] == "OPEN" or i["key"] in used]
    issues.sort(key=lambda i: (i["repo"], -i["number"]))
    snapshot = {"fetched_at": dt.datetime.now(dt.timezone.utc).isoformat(timespec="seconds"), "issues": issues}
    temp = OUT.with_suffix(".tmp")
    temp.write_text(json.dumps(snapshot, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")
    temp.replace(OUT)
    opened = [i for i in issues if i["state"] == "OPEN"]
    print(f"已更新 {len(issues)} 個 Issue，未結 {len(opened)} 個，其中 {sum(1 for i in opened if i['due'])} 個有期限")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
