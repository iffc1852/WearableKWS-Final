# 教師交接版｜證據與適用範圍

**新板重現尚待驗證。** 原板的執行紀錄與後來整理的操作程序分開看。下表只列決定交付版本所需的資料。

|原板紀錄|實際結果|不可推論|
|---|---|---|
|M17 自動通知 2026-12-07|開機、熱點、SNTP、STOP／YES／HELP 各一次 HTTPS 成功，有 message_id，使用者確認收到三筆。STOP 與主機發話窗有時序疑慮|不能說三次都由指定發話引起。這是最後有三個不同關鍵字完整收件證據的一版|
|M18 Candidate A 2026-12-08|啟動與持續音訊通過。30 題提示窗內 STOP 8/10、YES 9/10、HELP 8/10。背景及非關鍵字 40 秒內有 6 筆結果，安靜 30 秒 0 筆。Wi-Fi 與 SNTP 成功|非樣本級對齊。Serial 有三筆 HTTP 200，收件人回報 STOP 3、YES 1、HELP 0。第四筆未能對應，三詞端到端未通過|
|M19 Speech12 與 DemoFix|Speech12 在主機提示窗內有 12 次對應結果，未做線上收件。另一版 DemoFix 觀測到 STOP 及送出嘗試，因額外事件中止|兩場不可拼成一次成功驗收，沒有完整收件證明|
|M19 Family20|讀回正確、20 詞註冊，開機約 4.07 秒的觀測後，AFE 欄位檢查停止|未證明 20 詞逐一可辨識、持續運作或逐詞收件|

## 交付判斷

- 原板三詞收件基準 M17 App 的本機保存檔 SHA256 為 `408129bc5f2c37bc953f710b4f0e8bf39aa9346dea5eff9b0607c711220abd22`。CHECKPOINT 的 source_commit 為 UNPROVEN。部署時的 platform.c 保存檔和後來開發樹不同，故不把後來的 M17 樹當作已驗證原始碼，也不出貨該映像。
- [English_Stable](English_Stable/README.md) 採可追溯到建置目錄、來源快照及原板讀回的 M18 三詞版。這是教師重現起點。若以「每詞皆正確收件、且可證明整套原始碼精確對版」為條件，目前沒有符合全部條件的版本。
- [M19 結案成果](RESULTS.md) 是後期的 20 詞展示成果，保留在原路徑。GUIDE.md 的 App-only 假設已有相容模型和設定，不供首次燒錄。教師 ZIP 和 GitHub 使用相同原始碼。
- 本次比對既有檔案與結構，沒有重建韌體、讀取現場裝置、換 Bot 或發訊息。教師自備 NVS 工具與 Windows 重建步驟屬新增交接材料，尚無乾淨新機與新板驗收。首次接通前應由教師確認私有資料保管、收件人及誤發風險。

下列來源索引僅供原專案查核。

M17 Auto Telegram Hardware E2E 20261207_155056、M18 CandidateA Hardware RealVoice 20261208_214823、M19 Speech12 Result、M19 DemoFix Live Result 20261215_043619、family20_deploy_v1 的 PROD_APP_WRITE 與 PROD_BOOT。
