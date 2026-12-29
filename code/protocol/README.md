# Telemetry & Command Protocol (`code/protocol/`)

本目錄是 Rocket 2027 雙飛控、`ground_receiver` 與 `apps/ground_station` 共用的 wire-format 唯一真源（Single Source of Truth）。

## 協定家族

| 協定 | 幀長 | 用途與特性 |
| --- | :---: | --- |
| **Telemetry v3** | **104 bytes** | Rev2 雙飛控正式格式：Little-Endian、保留與 v2 相容 5-byte 幀頭（`A5 5A`, `ver=3`, `len=104`, `type=1`）、Smallest-Three 無損四元數、偏移 `-500 m` 高度（`0.1 m`）、`2 Pa` 氣壓、**16-byte 對稱 `Peer Embedded Summary`（含 `peer_cfg_rev`）**、`CRC-16/CCITT-FALSE`。SX1262 SF8/500 kHz airtime `79.49 ms`（5 Hz 佔空比 `39.7%`）。 |
| **Command v3** | `16 / 36 / 34 / 24 B` | Challenge-Response 雙端授權協定：`ChallengeReq` (16 B)、`ChallengeResp` (36 B)、`SignedCmd` (34 B，34-byte canonical HMAC-SHA256 `MAC64`)、`DualAck` (24 B)。 |
| **Telemetry v2** | **64 bytes** | 歷史／唯讀相容格式（`A5 5A`, `ver=2`, `len=64`, `type=1`），供舊版 `firmware/flight_computer/` 與歷史紀錄回放使用。 |

## 目錄責任

```text
schema/telemetry_v3.json         Telemetry v3 (104 B) canonical schema
schema/command_v3.json           Command v3 canonical schema
schema/telemetry_v2.json         Telemetry v2 (64 B) legacy schema
tools/generate_protocol.py       C++/Python constants 與 golden vectors 產生器（含 --check）
tools/check_schema.py            schema 與 consumer 一致性檢查
tools/v3_log_to_csv.py           雙機 50 Hz 二進位 v3 SD 紀錄離線轉 CSV
python/rocket_protocol/          共用 Python 函式庫（含 MixedTelemetryStreamParser）
cpp/TelemetryProtocol/           共用 C++17 函式庫（含零依賴 CryptoSha256 / HMAC-SHA256）
golden_frames/vectors.json       v2 跨語言黃金向量
golden_frames/vectors_v3.json    v3 / Command v3 跨語言黃金向量
tests/                           Python 回歸測試（16 cases）
```

Generated offset、flag、CRC 或 sentinel constants 不得在 consumer 內手工複製。修改 schema 後必須重新產生並通過所有檢查。

## 驗證

從 `code/` 目錄執行：

```bash
python3 protocol/tools/generate_protocol.py --check
python3 protocol/tools/check_schema.py
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=protocol/python \
  python3 -m unittest discover -s protocol/tests -q
```

`--check` 失敗代表 schema、generated constants 或 golden vectors 發生 drift；在修正並通過前不得燒錄韌體。
