# 備用三詞版｜M18 Candidate A

**非最後展示版。** 此資料夾保留一組在原板有開機、真人辨識與網路收件紀錄的來源及設定，不表示逐次辨識、通知對應或長期穩定性全部合格。若評量要求三個不同詞逐筆收件，最近完整證據是 M17。沒有一版通過 20 詞逐詞真人與逐詞收件。

[Windows 首次建置](../docs/WINDOWS.md) · [新板寫入與驗收](../docs/FLASH.md) · [設定製作](../configs/README.md) · [成績與限制](../RELEASE_NOTES.md)

## 備用建置注意

僅在明確需要比較三詞時，在主教學的建置階段另選 English_Backup_M18/app，省略 M19 三個專用旗標，仍需指定 WKWS_ROOT、M17_RUNTIME_NO_SEED=1 和 M16_LOCAL_ONLY=0。使用本目錄的 check_images.py。只應看到 STOP、YES、HELP。不要混用兩版的 build 或檢查結果。

## 為何保留三詞

XIAO ESP32S3 Sense 的 PDM 麥克風經 GPIO42 時鐘、GPIO41 資料擷取 16 kHz 音訊，交給 AFE 和英文 mn7_en。裝置註冊 1 STOP、2 YES、3 HELP。網路工作透過 Wi-Fi STA、SNTP 和 Telegram HTTPS 傳送繁體中文訊息。分數未經機率校準。LIVE_ONLY 使用 2 秒全域冷卻，斷線不累積待送語音。沒有小時或每日上限，背景誤觸也可能發送。示範禁用正式救援用途。

[原始程式](app/main/main.c) · [控制與網路](app/components/m16/platform.c) · [通知策略](app/components/m16/m18_notice.c) · [設定載入](app/components/m16/m17_softap.c) · [配置表](app/partitions_candidate.csv)

## 版本及來源

ESP-IDF 5.5.6、ESP-SR 2.6.1、MN7 English Q8。app 保留 M18 integrated_demo_v1 的原始檔。CMake 須指定 WKWS_ROOT 指向交接根目錄。正式基準使用 M17_RUNTIME_NO_SEED=1。輸出檔仍叫 wkws_m15_mn7_en.bin，啟動訊息也沿用 M15 標籤，請按雜湊識別。

原建置目錄與本機備存 App 及歷史讀回 SHA256 一致。未鎖定當年每行來源對應的 Git commit，教師重建可能因工具路徑、時間戳和相依版本而產生不同雜湊。下表是原始建置檔，非新板讀回值。

|檔案|bytes|SHA256|
|---|---:|---|
|bootloader/bootloader.bin|20480|01de47b1eef50b836aa00cc5bc4ebcd168a0d8a303c9ee33b42ad15e80306b32|
|partition_table/partition-table.bin|3072|60971245ef33af5cf3b5d60e6082c22b117d74f22c1280b1b6259e3d76cfa101|
|wkws_m15_mn7_en.bin|1862432|2613114a4ba810c4dec77851144e3519fd6b61100abd1904837ab9e51f6c5715|
|srmodels/srmodels.bin|2761093|fc5ad339684bd05ec38c9f240d66b318e3b26b0cfd85dcefe50e6629648996bb|

原板沿用英文模型包 ee88ff4b7ab3bf2cdbbf2ebb2aa4b707b33d5c7058d6b8ad15de79a20ea5b583。兩包的 [六個內部檔案](model_files.json) 名稱、長度與 SHA256 均相符。包的索引順序可不同。只交付原始碼、依賴鎖定與雜湊。沒有可直接燒錄的 Release，避免散布第三方資產或帶入學生的設定。
