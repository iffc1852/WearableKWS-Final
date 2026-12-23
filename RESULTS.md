# Family20 實機結果與限制

| 項目 | 結案時的實際證據 |
|---|---|
| App 寫入與讀回 | 映像一致，寫入範圍外資料核對相同 |
| MultiNet 7 | 成功註冊 20 個命令，未逐詞完成人聲驗收 |
| 音訊處理 | 約 4.07 秒觀測期間，Capture、Feed、Fetch 持續前進，最後計數分別為 203、406、126。當時 Queue Drop 與推論錯誤均為 0 |
| 驗收限制 | 主機 AFE 欄位檢查中止，現有摘要不足以區分缺欄、解析問題或錯誤計數增加。無法確認長時間穩定性 |
| Telegram | 專題開發期間曾完成三詞自動通知及收件驗證。Family20 的 20 詞收件與誤報率尚未驗證 |

## 映像識別

Family20 檔案 1,865,424 bytes，現存寫入紀錄中的讀回 SHA256 為 05157fa095e46874c585a8aa3f1ef547d03484289dc348a9ca926d5db2a78342。原建置為 ESP-IDF 5.5.6、M17_RUNTIME_NO_SEED=ON、M19_DIAG_NO_TELEGRAM=OFF、M19_PCM_REPLAY=OFF、M19_VAD_SHADOW=ON。此處提供來源快照，未證明可由特定 Git commit 逐位元重建。歷史檔案與本次整理時的資料核對不等於新增實機測試。
