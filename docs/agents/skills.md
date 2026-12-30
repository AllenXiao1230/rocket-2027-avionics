# Agent Skills 索引

本檔記錄 `rocket-2027-avionics/.agents/skills/` 目前安裝的 **48 個** skill，作為 `AGENTS.md` 的查閱索引。

- 來源鎖定檔：`skills-lock.json`（記錄 **46 個** skill 的來源 repo、路徑與 hash）
- 慣例設定文件：`docs/agents/issue-tracker.md`、`docs/agents/triage-labels.md`、`docs/agents/domain.md`

> **現況與版控說明（2026-12-31 更新）**
> - `easyeda-api`：存在於 `.agents/skills/easyeda-api/`，**未**列入 `skills-lock.json`；已於 `.gitmodules` 正式登記為 Git Submodule（`https://github.com/easyeda/easyeda-api-skill.git`，鎖定 commit `0a4d671b3df9bcb5c305d32cca30452854be6697`，設定 `ignore = untracked` 忽略本機 `node_modules/`）。
> - `pcb-layout-design`：存在於 `.agents/skills/pcb-layout-design/`，**未**列入 `skills-lock.json`，但已納入 Git 追蹤；來源記於 `.agents/skills/pcb-layout-design/.source.json`（`studio-edul/pcb-layout-skill`，commit `62921624db3dffdb0afa097f6b270f68acde3c4d`，MIT）。

## 嵌入式 / 韌體 / C++ / Python

| Skill | 來源 | 用途 |
| --- | --- | --- |
| `build-platformio` | `LeoKemp223/embed-ai-tool` | 透過 PlatformIO CLI 解析環境設定、編譯嵌入式工程並定位韌體產物 |
| `flash-platformio` | `LeoKemp223/embed-ai-tool` | 透過 PlatformIO CLI 依 `platformio.ini` 上傳設定燒錄韌體 |
| `debug-platformio` | `LeoKemp223/embed-ai-tool` | 透過 PlatformIO 內建 GDB 對目標板進行下載暫停、附加與崩潰現場分析 |
| `embedded-systems` | `Jeffallan/claude-skills` | MCU 韌體開發、RTOS 應用與功耗最佳化參考 |
| `cpp-coding-standards` | `affaan-m/ECC` | 基於 C++ Core Guidelines 的 C++ 撰寫、審查與重構規範 |
| `cpp-testing` | `affaan-m/ECC` | C++ 單元測試、GoogleTest/CTest 設定、flaky test 與 coverage/sanitizer 排查 |
| `python-testing-patterns` | `wshobson/agents` | pytest、fixtures、mocking 與 TDD 測試策略 |

## EDA / PCB 硬體

| Skill | 來源 | 用途 |
| --- | --- | --- |
| `easyeda-api` | `easyeda/easyeda-api-skill`（Git Submodule，未入 `skills-lock.json`） | EasyEDA Pro（嘉立創 EDA 專業版）API 與 bridge 操作 |
| `pcb-layout-design` | `studio-edul/pcb-layout-skill`（記於 `.source.json`，未入 `skills-lock.json`） | PCB 佈局設計與決定性規則檢查（去耦、電源、晶振、馬達驅動等） |

## 文件處理

| Skill | 來源 | 用途 |
| --- | --- | --- |
| `docx` | `anthropics/skills` | 建立、讀取、編輯 `.docx` / `.dotx` |
| `pdf` | `anthropics/skills` | 讀取、擷取文字/表格、合併與操作 PDF |
| `pptx` | `anthropics/skills` | 建立、讀取、編輯 `.pptx` / `.potx` |
| `xlsx` | `anthropics/skills` | 讀取、編輯與操作試算表 |

## 工程設計、除錯、審查與交付（`mattpocock/skills`）

| Skill | 用途 |
| --- | --- |
| `ask-matt` | 依情境路由選擇合適的 skill 或流程 |
| `code-review` | 依 Standards 與 Spec 雙軸審查變更 |
| `codebase-design` | Deep modules 介面設計與共用詞彙 |
| `diagnosing-bugs` | 棘手 bug 與效能回歸的結構化診斷迴圈 |
| `domain-modeling` | 建立與收斂領域模型、`CONTEXT.md` 與決策紀錄 |
| `implement` | 依 spec 或 tickets 實作功能 |
| `improve-codebase-architecture` | 掃描可深化模組並產出視覺化 HTML 報告 |
| `prototype` | 建立一次性原型驗證狀態機或邏輯假設 |
| `research` | 針對高可信一手來源調查並輸出 Markdown 報告 |
| `resolving-merge-conflicts` | 處理進行中的 git merge/rebase 衝突 |
| `tdd` | 測試驅動開發（red-green-refactor） |
| `to-spec` | 將目前對話整理為 spec 並發布至 issue tracker |
| `to-tickets` | 將計畫或 spec 拆解為具相依邊界的 tracer-bullet tickets |
| `triage` | 依五種標準角色將 issue / PR 分類、驗證並整理成 agent-ready briefs |
| `wayfinder` | 跨 session 大型任務的決策 ticket 地圖規劃 |

## 工作流、協作與工具設定（`mattpocock/skills`）

| Skill | 用途 |
| --- | --- |
| `claude-handoff` | 將目前對話交接給新的背景 agent |
| `git-guardrails-claude-code` | 設定攔截危險 git 指令的 Claude Code hooks |
| `grill-me` | 透過高強度提問收斂計畫或設計 |
| `grill-with-docs` | 收斂計畫並同步建立 ADR / glossary 文件 |
| `grilling` | 壓力測試計畫、決策或想法 |
| `handoff` | 將目前對話濃縮成 handoff 文件 |
| `loop-me` | 反覆收斂工作區 workflow 規格 |
| `setup-matt-pocock-skills` | 初始化 repo 的 issue tracker、triage labels 與 domain docs 設定 |
| `setup-pre-commit` | 設定 Husky / lint-staged / typecheck / tests pre-commit hooks（JS/TS） |
| `setup-ts-deep-modules` | 為 TypeScript repo 設定 dependency-cruiser |
| `migrate-to-shoehorn` | 將測試檔 `as` 斷言遷移至 `@total-typescript/shoehorn` |
| `scaffold-exercises` | 建立練習題目錄骨架 |
| `teach` | 在工作區內教學新概念或技能 |
| `to-questionnaire` | 將待決策事項轉成問卷 |
| `wait-what` | 要求重新用更清楚的方式說明上一段內容 |
| `wizard` | 產生引導人類操作的互動式 bash wizard |
| `writing-beats` | 將素材編排成論述節奏 |
| `writing-for-agents` | 撰寫給 agent 閱讀的 skills / `AGENTS.md` / `CLAUDE.md` |
| `writing-fragments` | 探索階段收集原始寫作片段 |
| `writing-shape` | 逐段整理素材成文章 |

## 相關跨 repo 備註

- 團隊文件庫 `rocafarocket/` 未維護獨立 skill 清單，僅在個別工具 README/筆記中提及外部 skill（例如 `pptx`、`easyeda-api-skill`、`i-have-adhd`）；其中 `rocafarocket/ROCAFA-Recycle/AGENTS.md` 的本機 skill 路徑屬於隊友個人環境設定，不適用本 repo。
