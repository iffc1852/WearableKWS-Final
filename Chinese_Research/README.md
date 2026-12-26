# 中文研究交接｜新板與中文辨識均待驗證

先完成 M19 Family20 英文基準，保存四個映像與 SHA256。這裡只規劃單一中文模型實驗，沒有提供已驗證中文版。勿把中文模型直接燒到原英文 App。

## 來源及選型

[ESP-SR 2.6.1 元件](https://components.espressif.com/components/espressif/esp-sr/versions/2.6.1) · [MultiNet 命令說明](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/speech_command_recognition/README.html) · [ESP-SR 原始碼](https://github.com/espressif/esp-sr)。以實際鎖定版本的 Kconfig 和 include/esp32s3 為準。依 Windows 指南下載後在 firmware/software_app/managed_components/espressif__esp-sr/model/multinet_model 查看 mn7_cn、mn6_cn、mn5q8_cn 和 fst/commands_cn.txt。ESPRESSIF MIT 適用於 Espressif 產品，核對元件與模型個別條款再散布。倉庫沒有附模型。

- 建議先試 ESP32-S3 的 MN7 中文 Q8，維持現有 IDF 5.5.6 和 SR 2.6.1。目錄內四檔長度 158、2,659,972、4,656、6,601 bytes，共 2,671,387 bytes。另加索引與 fst，必須以新的 srmodels.bin 為準。3 MiB 分區理論尚餘 474,341 bytes 給額外資料。與前期摘要的 2,671,587 口徑不同，未以該摘要作為燒錄長度。
- 8 MiB Flash 沿用 2 MiB App、3 MiB model、64 KiB m17safe，AFE 與應用程式連結，不另建 AFE 分區。變更後先看 flasher_args.json。原模型區 0x310000–0x60FFFF。保留舊 NVS、設定、Bootloader 和分區。
- 5＋5 實際封裝 4,381,039 bytes，超出 1,235,311。5＋4 雖可容納，既有 S3 版執行庫缺 MN4。語言切換無法證明同時自動辨識，本輪不並載。

## 隔離實驗步驟

1. 建立新的工程副本，排除原建置快取。確認目標不存在。以下使用上層根目錄與已下載的元件，不動Family20 英文工程。

```powershell
$Lab=Join-Path $Root 'Chinese_Research\lab'
if(Test-Path $Lab){throw 'Lab exists'}
robocopy "$Root\English_Stable\app" $Lab /E /XD build managed_components .git /XF sdkconfig.old
if($LASTEXITCODE -ge 8){throw 'Copy failed'}
Set-Location $Lab
$WK=$Root.Replace('\','/')
idf.py -B build -D "WKWS_ROOT=$WK" -D M17_RUNTIME_NO_SEED=1 -D M16_LOCAL_ONLY=1 -D M19_DIAG_NO_TELEGRAM=ON -D M19_PCM_REPLAY=OFF menuconfig
```

2. 在 ESP-SR 選單設英文 NONE、中文 MN7 Q8，核對 CONFIG_SR_MN_CN_MULTINET7_QUANT=y、CONFIG_SR_MN_EN_NONE=y、CONFIG_MODEL_IN_FLASH=y。確認產物只有所選中文模型。此時尚不能直接執行英文主程式。
3. 在副本 main/main.c 修改 esp_srmodel_filter 的語言為 cn、名稱檢查為 mn7_cn、使用 ESP_MN_CHINESE。main/CMakeLists.txt 移除英文 --wrap=esp_mn_commands_add 與 fixed_g2p.c 專用依賴，同步處理對固定英文登錄器的呼叫。同步檢查 main.c 的 20 詞數量檢查、m19_vad_shadow.h 及 ID 1 的診斷名稱，不能把中文 ID 1 標記成 I NEED HELP。保留失敗停止，改檢查中文表回傳值。不要略過 create、取樣率、chunk 或命令表驗證。
4. 依實際 esp_mn_speech_commands.h 建立中文表。示意順序為 esp_mn_commands_alloc → esp_mn_commands_add → esp_mn_commands_update → 逐項讀回 → 停止推論後釋放。先看 fst/commands_cn.txt 的無聲調拼音。候選 1 ting zhi（停止）、2 que ren（確認）、3 jiu ming（救命）。模型是否接受、發音及混淆均未測。中文不可沿用英文音素欄位比對。檢查原模型是否預載命令，確認表中只有這三個 ID。
5. 第一階段離線實驗需在副本隔離網路啟動與通知提交，保持熱點關閉，不能只靠沒有配置。先執行 `idf.py -B build build`，檢查本次 App ≤ 2,097,152 bytes，模型 ≤ 3,145,728 bytes；核對中文包目錄及分區表與英文版相同的位址。英文 check_images.py 會拒絕中文包，不能拿這個拒絕當中文失敗。建置與註冊無法替代實機推論。
6. 經教師另外批准才做 App＋model 成對更新，先備份，兩份驗證成功前避免啟動。每詞 5 次，先安靜再加入對話及風扇各一分鐘。記錄命令 ID、候選分數、錯詞、漏判及誤觸。不要保存未經同意的人聲。16 kHz 下每幀期限為 chunk_samples / 16000 秒。量測 AFE、MN7、PSRAM 與內部 RAM 最低餘量、最大連續區塊、queue_drop、WDT；8 MiB PSRAM 為總量，中文峰值未知。
7. 離線穩定後先驗 Wi-Fi 與授時，再在實驗副本的 components/m16/include/m19_notify_policy.h 將允許範圍限制為中文實驗的 1～3，令 m19_notice_word 明確映射到 M18_WORD_STOP_ZH、M18_WORD_YES_ZH、M18_WORD_HELP_ZH。不要沿用英文的 ID 1～3 或偏移映射。僅在獨立網路驗證階段、取得許可後，才另建 M16_LOCAL_ONLY=0、M19_DIAG_NO_TELEGRAM=OFF 的實驗映像，確認 m18_notice.c 顯示中文詞、語言與統一事件。保留冷卻和單次嘗試。另取發送許可，先測一筆並確認收件，再驗證其他兩詞及 TLS 峰值。

## 回到英文

保留教師驗過的英文 App、英文模型、分區表及雜湊。若實驗失敗先關熱點並停止；確認分區和設定格式未變，取得教師同意後，按 [寫入文件](../docs/FLASH.md) 的 write_flash 與 verify_flash 步驟，只使用英文 0x110000 App 和 0x310000 model 這兩組參數，兩者都讀回相符再啟動。若分區已變、備份缺失或不確定 NVS 相容，停止。不得自動回退或以別人的 NVS 取代教師設定。
