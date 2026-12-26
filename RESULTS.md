# Family20 實機結果與限制

| 項目 | 結案時的實際證據 |
|---|---|
| App 寫入與讀回 | 映像一致，寫入範圍外資料核對相同 |
| MultiNet 7 | 成功註冊 20 個命令，未逐詞完成人聲驗收 |
| 音訊處理 | 約 4.07 秒觀測期間，Capture、Feed、Fetch 持續前進，最後計數分別為 203、406、126。當時 Queue Drop 與推論錯誤均為 0 |
| 驗收限制 | 主機 AFE 欄位檢查中止，現有摘要不足以區分缺欄、解析問題或錯誤計數增加。無法確認長時間穩定性 |
| Telegram | Family20 此段沒有辨識事件，也沒有連網或收件證據。先前版本的結果見[時間線](RELEASE_NOTES.md) |

## STOPPED_NO_RETRY 能證明什麼？

[原始結果的必要欄位](docs/FAMILY20_EVIDENCE.json) 顯示硬體寫入和主機開機驗收為兩個不同步驟。主機工具 boot_offline.py 第 27、45 行對 feed_errors、fetch_bad_ret、fetch_bad_ptr、fetch_bad_len 要求每欄都存在且字串等於 0。先前一行曾通過（markers 包含 afe），失敗時只列出整組欄名。沒有保存觸發錯誤那一行的四個值。缺少 READY 等標記也不能當作完整開機通過。

- 若欄位因序列資料截斷或混行遺失，主機就會中止，即使其餘指標仍正常。
- 若計數真的增加，[main.c](English_Stable/app/main/main.c) 的 Feed／Fetch 異常分支會增加 gaps 並呼叫 stage_fault，可能造成實際停止。不能武斷認定只是驗收太嚴。
- 最近完整資源列 stopped=0、fault_code=0、gaps=0，僅代表當時未觀察到故障。4.07 秒內 events=0，沒有指定發話分母。沒有足夠資料判斷後續成功或失敗。

重現時把 AFE 當行和前後資源列一起保存，按新板實際觀測另行評分。不得因未做完 20 詞就判定不能用。

## 映像識別

Family20 檔案 1,865,424 bytes，現存寫入紀錄中的讀回 SHA256 為 05157fa095e46874c585a8aa3f1ef547d03484289dc348a9ca926d5db2a78342。原建置為 ESP-IDF 5.5.6、M17_RUNTIME_NO_SEED=ON、M19_DIAG_NO_TELEGRAM=OFF、M19_PCM_REPLAY=OFF、M19_VAD_SHADOW=ON。此處提供來源快照，未證明可由特定 Git commit 逐位元重建。歷史檔案與本次整理時的資料核對不等於新增實機測試。
