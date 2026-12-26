# WearableKWS｜ESP32-S3 英文語音辨識與 Telegram 通知

**教師用新板重現尚待驗證。** 收音、辨識與 HTTPS 在板上執行，不需學生電腦或帳號。使用 XIAO ESP32S3 Sense、8 MiB Flash 與 8 MiB PSRAM。若沒有倉庫權限，直接使用教師交接 ZIP。

## 教師快速入口

|想做的事|閱讀順序|
|---|---|
|在新板重現 STOP、YES、HELP|[英文基準](English_Stable/README.md) → [Windows 建置](docs/WINDOWS.md) → [自行設定](configs/README.md) → [完整燒錄及驗收](docs/FLASH.md)|
|使用 Codex 協助|[四段教師指令](CODEX_TEACHER_GUIDE.md)|
|查核原板成績與限制|[版本證據](RELEASE_NOTES.md)|
|改做中文單語研究|[隔離研究指南](Chinese_Research/README.md)|

新板需要 Bootloader、分區表、App 及模型。連網通知另需教師的設定。**請勿在新板使用下方 M19 既有板更新指南。** 英文重現基準是 M18，M17 留有三詞收件證據，M19 是後期展示成果。

---

## M19 Family20 結案展示

我想知道，一塊只有 8 MiB Flash 的小型開發板，能不能自行聽出求助語句，再透過手機熱點傳送通知？本專題把辨識留在裝置上。即使沒有網路，語音處理仍可在本機執行。通知需要網路及有效設定。說出 CALL MY FAMILY 只會產生文字通知候選，沒有撥號或通報救援功能。

## 系統如何運作

```text
板載麥克風 → PDM 16 kHz → AFE 音訊前處理 → MultiNet 7 English
                                             ↓ 命令 ID、分數、偵測時間
Telegram ← HTTPS ← Wi-Fi STA / iPhone 熱點 ← 有界佇列與 2 秒冷卻
```

Seeed XIAO ESP32S3 Sense 使用 ESP32-S3、8 MiB Flash、8 MiB PSRAM。PDM 時脈接 GPIO42、資料接 GPIO41。USB 提供電源與序列監看，電腦無須代跑辨識。VAD 只觀察語音活動，沒有以 0.16 分數門檻拒絕事件。

## 20 項英文命令

| ID | 語句 | 類別 |
|---|---|---|
| 1 | I NEED HELP | 核心 |
| 2 | CALL MY FAMILY | 核心 |
| 3 | HELP | 核心 |
| 4 | NEED WATER | 生活需求 |
| 5 | NEED FOOD | 生活需求 |
| 6 | I'M THIRSTY | 生活需求 |
| 7 | I'M HUNGRY | 生活需求 |
| 8 | I'M HURT | 求助及警示 |
| 9 | I CAN'T BREATHE | 求助及警示 |
| 10 | CALL POLICE | 求助及警示 |
| 11 | CALL AMBULANCE | 求助及警示 |
| 12 | EMERGENCY | 求助及警示 |
| 13 | I'M LOST | 求助及警示 |
| 14 | LEAVE ME ALONE | 求助及警示 |
| 15 | DON'T TOUCH ME | 求助及警示 |
| 16 | FUCK | 不當用語辨識 |
| 17 | BITCH | 不當用語辨識 |
| 18 | SHIT | 不當用語辨識 |
| 19 | ASSHOLE | 不當用語辨識 |
| 20 | IDIOT | 不當用語辨識 |

最後五項用於辨識不當言語。請事先取得參與者同意，展示時避免向無關人員發送通知。詳見[音素對照表](artifacts/m19/family20/COMMAND_LIST.csv)。其中 PASS 僅指發音轉換。

## 從程式追蹤一次偵測

1. [main.c](artifacts/m19/family20/app/main/main.c) 建立收音和推論任務，向英文模型登錄命令。fixed_g2p.c 另處理模型載入時的內建詞。
2. [通知映射](artifacts/m19/family20/app/components/m16/include/m19_notify_policy.h) 保留 ID 1～3，其餘 ID 加 3 跳過舊中文列舉。Family20 的 20 詞都有通知資格。還須出站開啟、分數有效、設定可用、Wi-Fi 在線及時間可信才能入列。
3. [platform.c](artifacts/m19/family20/app/components/m16/platform.c) 檢查診斷開關與分數。[m18_notice.c](artifacts/m19/family20/app/components/m16/m18_notice.c) 處理去重、全域 2 秒冷卻、超過 2 秒的過期事件與繁中訊息。分數未校準，時間未同步時明示未同步。
4. LIVE_ONLY 即時通知採容量 4 筆的佇列，網路工作與收音分離。未確認的 HTTPS 結果不自動重送，無每小時或每日配額。舊 Pending 不作為即時發送來源，不能保證離線事件日後補達。

## 開發概要與成果

從三個英文關鍵字擴充到 20 組命令後，我把兩個容易受環境聲音干擾的短詞換成 I NEED HELP 和 CALL MY FAMILY，並保留 HELP。這樣能否降低誤報，仍需在相同噪音下比較。

結案版已在裝置上完成映像讀回與 20 詞註冊。完整收音穩定性及 20 詞的實際收件情況尚未驗證。這是課程展示原型，請勿依賴它提供緊急救援。

[建置與操作手冊](GUIDE.md) · [實機結果與限制](RESULTS.md) · [韌體原始碼](artifacts/m19/family20/app)

範例建置預設停用 Telegram 出站。倉庫不含私人連線設定、預編譯韌體或模型。