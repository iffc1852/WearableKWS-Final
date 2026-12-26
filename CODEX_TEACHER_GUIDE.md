# B｜教師使用 Codex 的四段操作指令

選用工具。無須 Codex 的路線見 [Windows 建置](docs/WINDOWS.md)。教師先自行下載 ZIP 或從 GitHub 複製公開倉庫。只開啟交接根目錄，勿掛載私密設定目錄。先安裝 [Windows 版 Codex](https://openai.com/codex/) 並以教師自己的帳號登入，選擇本機專案資料夾。也可依 [CLI 說明](https://developers.openai.com/codex/cli/) 安裝 Node.js LTS 後在 ESP-IDF PowerShell 執行：

```powershell
npm install -g @openai/codex
Set-Location C:\KWS
codex
```

依序貼入下列文字，每一段先看輸出。所有隱藏輸入、私人 Chat 核對與本地檔案保管均由教師自己做，不把 Token、密碼、Chat ID、私有映像或完整記錄貼到對話。若環境沒有本機 USB 權限，請 Codex 列出命令供教師在本機執行。

### 1　盤點環境與目標板

```text
請先閱讀 README.md、English_Stable/README.md、docs/WINDOWS.md、docs/FLASH.md。確認目前資料夾、Windows、ESP-IDF 5.5.6、Python、esptool、CMake、Ninja、Xtensa 及相依鎖檔版本。列舉序列埠，依插拔差異確認唯一 XIAO ESP32S3 Sense，禁止預設 COM 號。先不開埠。說明進入 ROM 的中斷影響，等我確認才查晶片、Flash 與安全狀態。PSRAM 留待開機核對。不得燒錄、擦除或讀取秘密。
```

### 2　重建英文基準

```text
只建置 M19 Family20 的 English_Stable/app。先確認根目錄、元件安裝狀況與 dependencies.lock，依 docs/WINDOWS.md 從官方來源取得缺少的相依項目。確認 WKWS_ROOT、IDF_TARGET、M17_RUNTIME_NO_SEED=ON、M19_VAD_SHADOW=ON、M19_PCM_REPLAY=OFF、M19_DIAG_NO_TELEGRAM=OFF 及英文 MN7。使用獨立 build，執行 English_Stable/check_images.py，核對本次 flasher_args.json、分區表、模型索引與實際檔案長度、SHA256。確認 ID 1、2 為 I NEED HELP、CALL MY FAMILY，禁止誤用 English_Backup_M18。列出差異或第一個錯誤，不能開 COM、讀取私人設定、燒錄或發送。
```

### 3　全新板寫入與功能驗收

```text
先依 docs/FLASH.md 核對實際埠、晶片、8 MiB、教師指定板的身份、四份映像、實際位址及分區。進 ROM 和備份前先請我確認。非空板停止。列出每個擦寫區間、重置、讀回及首次開機 NVS 影響，等我明確同意才按首次完整流程操作，不能使用 App-only。若需自己的設定，先讓我依 configs/README.md 於私密終端操作，含設定的寫入由我本人執行。不准清除 Flash、猜測路徑、自動回退或重試。先關熱點確認 PSRAM、20 詞註冊、60 秒收音與 I NEED HELP、CALL MY FAMILY、HELP 抽測，留意所有 20 詞都能觸發通知。網路會自動通知，另等我確認收件人與誤觸風險後才連線。分別記錄辨識、HTTP 與人工收件。
```

### 4　建立獨立中文實驗

```text
依 Chinese_Research/README.md 在全新 lab 複本研究 ESP-SR 2.6.1 中文 MN7 單模型。先驗 M19 Family20 英文映像備份和配置，核對本地 Kconfig、拼音格式及命令 API。隔離英文固定 G2P，保留 PDM 與 AFE，在副本中關閉網路及通知，準備停止、確認、救命三詞。只做離線建置與容量核對，逐項標示未實測事項。不要更改英文檔、模型分區、NVS 或實機。任何燒錄、覆蓋、重新分區或清除先列影響並取得我本人明確批准。
```
