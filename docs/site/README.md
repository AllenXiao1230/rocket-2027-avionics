# 工程手冊站

網站：<https://rocket.studioxuan.qzz.io/>。不用登入，有網址就能看。

不要放經費、廠商、個資、對內缺失。

## 各組怎麼改資料

每組改自己的檔案。在 GitHub 網頁打開，按鉛筆圖示修改，再送出 PR。

| 組別 | 檔案 |
| --- | --- |
| 航電（含酬載） | [`data/avionics.json`](data/avionics.json) |
| 回收 | [`data/recovery.json`](data/recovery.json) |
| 結構 | [`data/structure.json`](data/structure.json) |
| 公關 | [`data/public.json`](data/public.json) |
| 系工 | [`data/systems.json`](data/systems.json) |

系工的檔案另外放首頁數字（`numbers`）、審查日期（`milestones`）和火箭分段（`segments`）。GitHub 帳號對應的姓名和組別在 [`data/people.json`](data/people.json)。

一樣東西只放在一組，其他組用 `links` 連過去。

團隊頁的資料在 [`data/team.json`](data/team.json)：`about` 自我介紹、`history` 經歷、`skills` 專長、`links` 連結。照片放 `assets/people/`，`photo` 寫檔名，直式 4:5。只放本人同意公開的內容。

團隊頁長得跟官網一樣：`team_page.py` 排內容，頁首、頁尾和樣式借 `website/flight.html` 和官網的 CSS。補完、隊長看過，就用同一份內容放上官網。`assets/team-font.woff` 只有這一頁用到的字（Noto Sans TC，SIL OFL 1.1，授權在 `website/assets/fonts/`），新增的字會先用系統字型，隊長那邊重做字型後才會一致。

### 欄位

| 欄位 | 填什麼 |
| --- | --- |
| `id` | 英文代號，不可重複。網址和 `links` 會用到，定了就不要改 |
| `name`、`summary` | 名稱、一句話說明 |
| `owner` | 負責人姓名 |
| `status` | `設計中`、`製作中`、`測試中`、`完成`，四選一 |
| `blocked` | 卡住的原因。沒有卡住就留 `""` |
| `stage` | `PDR`、`CDR`、`FRR`，可以多個 |
| `specs` | 規格，一筆寫成 `["名稱", "內容"]` |
| `issues` | 相關 Issue，寫成 `av#30`、`str#16`、`rec#8` |
| `tests` | 測試的 `id`、`name`、`date`、`note`。日期沒定填 `null` |
| `todos` | 沒有開 Issue 的待辦：`text`、`owner`、`due` |
| `docs` | 文件，一筆寫成 `["名稱", "https://..."]` |
| `pages` | 要連到的詳細資料頁，例如 `power`、`recovery` |
| `links` | 關係圖的線：`to` 是對方的 `id`，`type` 填 `影響` 或 `連接`，`why` 寫理由，`src` 寫出處 |
| `checked` | 最後核對日期 |

日期一律寫成 `2027-01-07`。格式寫錯時，PR 的 CI 會失敗，並列出哪個檔案、哪一項、錯在哪。

## Issue 的期限

網站會抓航電、結構、回收三個公開庫的 Issue。在內文最上面單獨寫一行：

```text
期限：2027-01-07
```

沒有這一行，網站顯示「未定」。第一個期限過了、後面還有工作，就把日期改成下一個。

## 任務狀態樹

| 檔案 | 放什麼 |
| --- | --- |
| [`data/mission.json`](data/mission.json) | 30 種狀況、結局、相關項目、模擬曲線、地面站資料 |
| [`mission/`](mission) | 畫面的版面、樣式和程式 |

這些檔案由系統工程組的模擬產生，不要直接改，下次更新會蓋掉。有漏、有錯或項目連錯，請開 Issue 給系統工程組。

`items` 填項目的 `id`。各項目頁的「它出狀況會怎樣」就是從這裡來的，項目改了 `id` 要通知系統工程組。

## 外觀

深淺色跟著看的人的系統設定，右上角的按鈕可以手動切換。

圖片和字型放在 `assets/`，產生網頁時會包進同一個 HTML 檔，不連外部網站。換塗裝時，換掉 `assets/rocket-side.webp`：側視、透明底，左右剛好切齊鼻錐尖端和尾端，分段才會對準。

## 更新網站

需要 Python 3.10 以上，不用安裝套件。在庫的最上層執行：

```bash
python3 docs/site/build.py --check    # 只檢查資料格式
python3 docs/site/fetch_issues.py     # 重抓 Issue
python3 docs/site/build.py            # 產生網頁
```

網頁會輸出到 `docs/site/dist/index.html` 和 `docs/rocket_2027_overview.html`，兩份內容相同。

抓 Issue 失敗時會保留上一次的結果。公開庫不需要權杖；次數被 GitHub 限制時，再設定環境變數 `GITHUB_TOKEN`。

### 合併後要重新產生

改了 `data/` 的檔案並合併以後，網站不會自己變，要有人執行上面的 `build.py`。CI 只檢查格式，不會產生網頁。可以在網站主機設定，`main` 有新 commit 就執行一次。

`issues_snapshot.json` 只由 `fetch_issues.py` 產生，格式跟以前不同，不要再用舊的方法更新。

### 每天自動更新

這一段要在網站主機上設定，目前還沒設。下面是 cron 的例子，每天早上 6 點執行，路徑請換成主機上的位置：

```cron
0 6 * * * cd /path/to/handbook-build && git checkout -- docs && git pull --ff-only && python3 docs/site/fetch_issues.py; python3 docs/site/build.py
```

`/path/to/handbook-build` 要用另外 clone 的一份，只拿來產生網頁。`git checkout -- docs` 會丟掉 `docs/` 裡還沒 commit 的修改，不要在平常工作的資料夾執行。

## 改版面

版面和程式都在 `template.html`，改完重新產生網頁。`dist/index.html` 是產生出來的，不要直接改。
