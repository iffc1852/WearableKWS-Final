# 新板燒錄、操作與故障排除

以下是教師未來的操作步驟。**新板重現尚待驗證。** 先完成 [Windows 環境與建置](WINDOWS.md)。以下採 ESP-IDF 5.5.6 建置紀錄使用的 esptool 底線命令。先查 `python -m esptool --help`，若版本不接受這些命令，勿照抄寫入。每次接線、重新列舉後重新確認連接埠。不要同時開監控與 esptool。

## 1　先核對實體板

使用有資料線的 USB-C。確認老師同意中斷目前程式及進 ROM 才執行。若自動重置不通，依 [Seeed 板卡說明](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/) 進下載模式，重新列舉。不要循環重試。

```powershell
Set-Location "$Root\English_Stable\app"
python -m serial.tools.list_ports -v
$Port=Read-Host 'Enter verified COM port'
if($Port -notmatch '^COM[1-9][0-9]*$'){throw 'Invalid port'}
python -m esptool --chip esp32s3 --port $Port flash_id
if($LASTEXITCODE){throw 'Inspect chip and port'}
python -m esptool --chip esp32s3 --port $Port get_security_info
if($LASTEXITCODE){throw 'Inspect security state'}
```

必須確認 ESP32-S3、正確 MAC、8 MB Flash，未使用 Secure Boot／Flash Encryption 等不相容設定。MAC 僅供老師本機核對。flash_id 不能證明 PSRAM；先比對板卡型號，開機後必須看到 WK_M15_PSRAM bytes=8388608。若有安全限制、既有資料或板子來源不明，停下，不改 eFuse、不清除。

## 2　寫入範圍

來源為原建置 flasher_args.json 與 [分區 CSV](../English_Stable/app/partitions_candidate.csv)。DIO、40 MHz、8 MB。表內為可用區間，實際寫入按檔案長度向上對齊 4096 bytes。檔名相對 app/build。

|區段|含尾位址|新板輸入|
|---|---|---|
|Bootloader|0x000000–0x007FFF|bootloader/bootloader.bin，原檔占 0x0000–0x4FFF|
|Partition Table|0x008000–0x008FFF|partition_table/partition-table.bin|
|nvs、phy_init|0x009000–0x00EFFF、0x00F000–0x00FFFF|沒有配套映像，保留|
|m14o_archive|0x010000–0x10FFFF|保留|
|mn7_candidate|0x110000–0x30FFFF|wkws_m15_mn7_en.bin，Family20 原映像 1,865,424 bytes，擦寫至 0x2D7FFF|
|model|0x310000–0x60FFFF|srmodels/srmodels.bin|
|m17safe|0x610000–0x61FFFF|初期留白，或另行確認後放入教師設定|
|未配置|0x620000–0x7FFFFF|不使用|

**判斷分流**　真正全新板走第 3 節。出廠含測試程式也視為有資料，先取得備份與覆蓋許可。曾經安裝其他應用程式的板，不可當空白板。已具相容分區、模型、設定而單純更新 App，才走第 4 節。

## 3　全新板，首次完整燒錄

先以唯讀方式確認狀態。取得教師同意後將現況留在私有目錄，勿提交到倉庫。每次讀取都可能重置。以下嚴格路徑只放行全 FF 板。

```powershell
$Snapshot=Join-Path $env:LOCALAPPDATA ("KWS-before-"+[guid]::NewGuid()+".bin")
python -m esptool --chip esp32s3 --port $Port --after no_reset read_flash 0x0 0x800000 "$Snapshot"
if($LASTEXITCODE){throw 'Backup failed'}
Get-FileHash $Snapshot
python -c "import sys,pathlib; b=pathlib.Path(sys.argv[1]).read_bytes();sys.exit(0 if b==bytes([255])*8388608 else 1)" "$Snapshot"
if($LASTEXITCODE){throw 'Not blank. Preserve backup and review separately.'}
python ..\check_images.py
if($LASTEXITCODE){throw 'Image mismatch'}
```

教師先核對四個映像、裝置、位址和覆寫影響。**只有教師確認首次寫入才執行下一段。** 熱點關閉。若已備妥設定且要連網，輸入 WITH-CONFIG 表示另行准許寫入空白 m17safe。否則輸入 OFFLINE 僅寫四檔。之後開機可能正常初始化 m17safe 及更新 boot_seq。空白設定可見 pop_missing，不能用網路。

```powershell
$Mode=Read-Host 'Approved blank board only. OFFLINE or WITH-CONFIG'
$Images=@('0x0','build/bootloader/bootloader.bin','0x8000','build/partition_table/partition-table.bin','0x110000','build/wkws_m15_mn7_en.bin','0x310000','build/srmodels/srmodels.bin')
if($Mode -ceq 'WITH-CONFIG'){
 $Cfg=Join-Path $env:LOCALAPPDATA 'WearableKWS-Private\m17safe.bin'
 if((Get-Item $Cfg).Length -ne 65536){throw 'Config size'}
 $Images+=@('0x610000',$Cfg)
}elseif($Mode -cne 'OFFLINE'){throw 'Cancelled'}
python -m esptool --chip esp32s3 --port $Port --after no_reset write_flash --flash_mode dio --flash_freq 40m --flash_size 8MB @Images
if($LASTEXITCODE){throw 'Write failed. Stop.'}
python -m esptool --chip esp32s3 --port $Port --after no_reset verify_flash --flash_mode dio --flash_freq 40m --flash_size 8MB @Images
if($LASTEXITCODE){throw 'Verification failed. Do not boot.'}
```

驗證包括首次設定映像，須在第一次開機前完成。確認批次參數及埠沒有變化。若工具非預期自動開機，NVS 可能已變化，停止並查明，不重寫。只做 OFFLINE 後若要增加設定，須另外讀回 m17safe 並確認全 FF；若已初始化且非空，需先設計保留現有鍵的合法設定流程，不能直接補刷。建議有連網需求者第一輪即選 WITH-CONFIG，熱點仍保持關閉。

## 4　已有相容英文板，僅更新 App

另行備份整片並比對分區表、模型內容、設定格式與安全狀態。確認與目標建置一致，教師批准 App 擦寫與正常開機後才可操作。首次空板、中文轉英文、模型不符時均不適用。

```powershell
python ..\check_images.py
if($LASTEXITCODE){throw 'Images not approved'}
$App='build/wkws_m15_mn7_en.bin'
python -m esptool --chip esp32s3 --port $Port --after no_reset write_flash 0x110000 $App
if($LASTEXITCODE){throw 'Stop after failure'}
python -m esptool --chip esp32s3 --port $Port --after no_reset verify_flash 0x110000 $App
if($LASTEXITCODE){throw 'Do not boot'}
```

## 5　正常啟動與驗收

1. 核對驗證通過才正常重新上電或使用板卡的 Reset，不按住 BOOT。重新確認 COM。開啟 `python -m serial.tools.miniterm --dtr 0 --rts 0 $Port 115200`，Ctrl+] 離開。USB 重新列舉可能漏掉開機訊息，缺資料不能算通過。
2. 先離網。查看 WK_M15_BOOT、WK_M15_PSRAM、WK_M19_MODE 的 diag_no_telegram=0、pcm_replay=0、vad_shadow=1、filter_enabled=0，WK_M15_COMMAND 的 ID 1～20 各 rc=0，名稱應與 [清單](../English_Stable/COMMAND_LIST.csv) 相同、WK_M15_READY pdm=1 afe=1 multinet=1。至少 60 秒內 WK_M15_RES 的 captured/fed/fetched 持續增加，queue_drop、dma_ovf、infer_errors 不持續上升，無 WDT 或重啟。
3. 安靜 30 秒後依序說 I NEED HELP、CALL MY FAMILY、HELP，各一次，間隔 5 秒以上。核對 WK_M15_EVENT 的 command_id、accepted 和額外結果。前兩句預期 ID 1、2，單獨 HELP 為 3；注意長句尾端是否誤命中 HELP。抽樣 NEED WATER（4）及 EMERGENCY（12），其餘詞按需要離線測試。只記時刻、預期詞、輸出、錯詞、漏判，不錄音。
4. WITH-CONFIG 需見 WK_M17_RESTORE configured=1。取得教師同意向自己的私人聊天室實際發送後才開熱點。確認 WK_M17_WIFI_GOT_IP dhcp=1、WK_M17_SNTP_SYNC authoritative=1。僅試前述三個核心詞各一次。所有 20 詞都具通知資格，含不當用語，僅使用本人私人測試 Chat。分別記錄 WK_M18_LIVE_RESULT 的 http=200、message_id_present=1 及手機實收詞與時間。第三筆或非預期通知即關熱點。2 秒冷卻無硬上限，若必須保證上限則保持離線。
5. 若主機報 Telemetry mismatch，保存 WK_M15_AFE_DIAG 的四個數值及相鄰 WK_M15_RES。缺欄先查 Serial 截斷，非零時核對 gaps、stopped、fault_code 和後續計數。只看到中止訊息無法推斷裝置停止。不要反覆重刷。
6. 連不上先查 2.4 GHz、密碼與 DHCP，校時失敗查 DNS 及 NTP。HTTPS 失敗勿關閉 TLS 憑證驗證，UNKNOWN 不補送。pop_missing 查是否故意離線；config_rotation_invalid、NVS 錯誤、磁區不符時保留現況。收音異常先比對 AFE 數值及佇列，檢查麥克風排線和供電。若 PSRAM 不為 8 MiB，檢查板型與 Octal 選項。任何寫入失敗均停止，不自動清除、重刷或回退。
