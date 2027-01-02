# RAPTOR 對外官網

撰寫：◆CC 2026-12-31。狀態：第四版，2027-01-02 上線，共五頁。

空軍官校短期火箭研發小組的對外網站，給一般大眾和可能合作的公司看。隊內的工程手冊是 `docs/site/`，兩個站分開。

## 本機預覽

在這個資料夾執行，按 Ctrl+C 停止：

```powershell
python tools/serve.py
```

再開 <http://127.0.0.1:8311/>。不要用 `python -m http.server`，它不支援分段讀取，影片不能倒帶。

## 架構

純 HTML、CSS、JavaScript，沒有框架、建置步驟和資料庫，跟 2027 晚會網站同一種做法。
頁面不用行內樣式和行內程式，也不連外部字型，可以直接套嚴格的 CSP。

| 路徑 | 內容 |
| --- | --- |
| `index.html`、`flight.html`、`race.html`、`progress.html`、`partner.html` | 首頁、飛行、比賽、進度、合作。由隊長工作區的程式產生，直接改會被下一版蓋掉，要改請開 Issue |
| `assets/css/site.css`、`assets/css/pages.css` | 顏色、版面、手機版；`pages.css` 是各分頁的樣式 |
| `assets/css/film.css`、`assets/js/film.js` | 開場影片的播放、字幕和高度計 |
| `assets/js/pages.js` | 首頁點火箭拉開、進度頁的版本、更新紀錄篩選 |
| `assets/js/site.js` | 選單、沿箭身橫移、賽程狀態、公司名稱試印 |
| `assets/film/` | 開場影片、海報圖和靜態版的圖 |
| `assets/life/` | 箭身側面圖，分五張接起來 |
| `assets/images/` | 三關與六項測試的電腦模擬圖、雲海、火箭側面圖、隊徽、向量字標、分享圖 `share.jpg` |
| `assets/fonts/` | Noto Sans TC 子集與授權（SIL OFL 1.1），只含網站用到的字 |
| `tools/serve.py` | 本機預覽，不用部署 |
| `tools/subset_font.py` | 重做字型子集，不用部署 |

## 開場影片

- 兩個檔：`assets/film/film.mp4`（桌機橫式）和 `film-m.mp4`（手機直式），每秒 120 格，約 40 秒，沒有聲音。每一格都是 Blender 算的，沒有補幀。
- 往下捲一下或按「看飛行動畫」就開始播，播完才會進下一段。一直往下捲會快轉，往回捲會倒帶，按「跳過動畫」直接離開。
- 檔名後面的 `?v=` 是版本號。Cloudflare 會把樣式、程式、圖和影片記住 24 小時，所以直接改這些檔時，`index.html`（字型和 `rocket-hero.webp` 則是 `site.css`）裡那個檔的 `?v=` 也要換成別的字，不然訪客會看到新網頁配舊樣式。
- 字幕在 `index.html` 的 `.film-captions`，`data-from`、`data-to` 是起訖秒數，`data-ink` 是字的深淺。
- 開了「減少動態」或「省流量」、關掉 JavaScript、影片載不到、或直接點開檔案時，會變成一張圖配一段字的靜態版。
- 伺服器要支援分段讀取（Range），倒帶才會順。一般的靜態主機都有。CSP 要有 `media-src 'self'`。
- 影片由 Blender 算出來，算圖程式在隊長的私人工作區，要改畫面就開 Issue 說。
- 圖上的高度是示意，照「目標 3 公里」排的，不是模擬結果。

## 怎麼改

- 想到什麼直接在 PR 提建議，也可以自己改。
- 正式上線前，內容要有三、四年級隊員或教官看過。
- 不方便自己改的，開 Issue 寫清楚要改哪裡，隊長會找人改。
- 缺照片、影片、標誌這類素材，找公關行政組：跟 MUSE 說，或直接在群組講。

## 改內容時

- 改了文案，字型子集要重做，不然新的字會變成系統字型。
  把 `tools/subset_font.py` 的 `SRC` 指到 Noto Sans TC 可變字型再執行，需要 Python 的 `fonttools`。
- 賽程的完成狀態看 `li` 的 `data-end` 日期，過了會自己打勾。
- 正式上線前拿掉 `index.html` 的 `<meta name="robots" content="noindex">`，並把 `og:image` 改成正式網址開頭的完整路徑，分享圖才會顯示。

## 不能放的內容

- 酬載的細節。
- 還沒確認標誌的贊助商名稱。
- 還沒審核過的有人照片。三、四年級隊員或教官看過同意就可以用。
- 隊員的學號、電話、私人信箱。

圖都是電腦模擬，頁尾有註明「示意」。火箭後段塗裝還沒定案。
