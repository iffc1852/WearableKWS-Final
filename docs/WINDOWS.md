# A｜Windows 從零建置，不需 Codex

## 準備清單

- Seeed XIAO ESP32S3 Sense 主板及已扣妥的麥克風擴充板、天線、USB-C 資料線、穩定 USB 電源。一般 ESP32-S3 板須另外比對腳位、Flash 與 Octal PSRAM，不能直接套用。
- Windows 10/11 x64、Git for Windows、網路及足夠本機空間。全程用 ESP-IDF PowerShell。路徑採短英文且不含空格。
- 僅線上通知需要教師自己的 2.4 GHz 熱點、Telegram 帳號、專用測試 Bot 和私人聊天。可先驗證 Family20 離線辨識。

## 取得來源與工具

1. 拿到 WearableKWS_Teacher_Handoff.zip 後解壓，將含 README.md、English_Stable 和 firmware 的那層放在 C:\KWS。ZIP 不需要登入學生帳號。也可從公開倉庫取得原始碼，執行 `git -c core.autocrlf=false clone https://github.com/iffc1852/WearableKWS-Final.git C:\KWS`。兩種方式擇一。
2. 依 [Espressif Windows 安裝指南](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/get-started/windows-setup.html) 安裝 v5.5.6 及 ESP32-S3 工具、Python 環境。若安裝器不提供此版本，先安裝 Git 和 Python，再於空目錄執行下列替代步驟。不要任意改版或關閉安全政策。

```powershell
git clone --recursive --branch v5.5.6 https://github.com/espressif/esp-idf.git C:\esp\idf556
Set-Location C:\esp\idf556
.\install.ps1 esp32s3
. .\export.ps1
```

3. 使用安裝器的 ESP-IDF PowerShell 或上述已匯出的工作階段。重開終端時重新匯出。確認版本、工具和板子。先拔掉其他開發板，用插拔前後的連接埠差異及裝置管理員辨別 USB Serial/JTAG。以下列舉不開埠。

```powershell
$Root = 'C:\KWS'
Set-Location $Root
idf.py --version
Get-Command git,python,cmake,ninja,xtensa-esp32s3-elf-gcc
python -m esptool version
python -m serial.tools.list_ports -v
```

## 安裝鎖定元件

主工程關閉自動依賴管理。使用隨附的 [manifest](../firmware/software_app/main/idf_component.yml) 和 [鎖檔](../firmware/software_app/dependencies.lock) 在獨立暫存工程取得元件。每個區塊先核對結果，任何錯誤先停。已準備相同元件時可跳過下載，不覆蓋原件。

```powershell
$ErrorActionPreference='Stop'
$Deps=Join-Path $Root 'firmware\software_app'
$Dst=Join-Path $Deps 'managed_components'
if(Test-Path $Dst){throw 'Check existing dependencies first'}
$Scratch=Join-Path $env:TEMP ([guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $Scratch | Out-Null
Set-Location $Scratch
idf.py create-project deps
if($LASTEXITCODE){throw 'create-project failed'}
Set-Location deps
Copy-Item "$Deps\main\idf_component.yml" main\
Copy-Item "$Deps\dependencies.lock" .
$env:IDF_COMPONENT_MANAGER='1'
$env:IDF_TARGET='esp32s3'
idf.py reconfigure
if($LASTEXITCODE){throw 'dependency download failed'}
if((Get-FileHash dependencies.lock).Hash -ne (Get-FileHash "$Deps\dependencies.lock").Hash){throw 'Compare lock files before continuing'}
foreach($c in 'esp-sr','esp-dl','cjson','dl_fft','esp_new_jpeg'){
 if(!(Test-Path "managed_components\espressif__$c\CMakeLists.txt")){throw "Missing $c"}
}
Copy-Item managed_components $Dst -Recurse
Set-Location $Root
```

若鎖檔不同，先以 `git diff --no-index --ignore-space-at-eol "$Deps\dependencies.lock" dependencies.lock` 找出差異。若非單純換行差異，停止並確認管理器與下表。勿忽略版本或 component_hash 變動。

|元件|版本|來源與授權|
|---|---|---|
|[ESP-SR](https://components.espressif.com/components/espressif/esp-sr/versions/2.6.1)|2.6.1|ESPRESSIF MIT，Espressif 產品，模型依元件及各自條款|
|esp-dl / dl_fft|3.3.15 / 0.8.0|MIT|
|esp_new_jpeg|1.0.2|ESPRESSIF MIT|
|cJSON|1.7.19~2|MIT|

以上由 Espressif Component Registry 下載。檢查各自 LICENSE 與 idf_component.yml，不以專題名義另行授權。ESP-SR 的 model/multinet_model/mn7_en、fst 由 model/movemodel.py 讀取 sdkconfig 打包。缺檔就停止，勿從別人完整 Flash 取模型。

## 建置最後展示版 M19 Family20

請用乾淨目錄，勿沿用三詞版的 build。以下設定重現最後部署的自動通知模式。熱點先關閉，直到收件人同意測試。若只要離線展示，保持不提供私人設定即可。

```powershell
Set-Location "$Root\English_Stable\app"
$env:IDF_COMPONENT_MANAGER='0'
$WK=$Root.Replace('\','/')
idf.py -B build -D "WKWS_ROOT=$WK" -D M17_RUNTIME_NO_SEED=ON -D M16_LOCAL_ONLY=0 -D M19_VAD_SHADOW=ON -D M19_PCM_REPLAY=OFF -D M19_DIAG_NO_TELEGRAM=OFF -D IDF_TARGET=esp32s3 build
if($LASTEXITCODE){throw 'Build stopped'}
python ..\check_images.py
if($LASTEXITCODE){throw 'Image check stopped'}
```

預設 M19_DIAG_NO_TELEGRAM=ON 會禁止出站，M19_VAD_SHADOW 預設亦與展示版不同，不可省略上述旗標。使用本工程 sdkconfig，不用 set-target 重置它。檢查工具讀取 build/flasher_args.json、四份映像、分區表校驗及模型子檔，沒有寫入能力。原建置證據見 [英文基準](../English_Stable/README.md)。這次交接未在乾淨 Windows 重建。若舊版工具在 Windows 遇到路徑問題，先確認 python 指向 IDF 虛擬環境、元件路徑與專案根目錄。不要改模型或分區來繞過錯誤。

下一步看 [設定](../configs/README.md) 及 [首次燒錄](FLASH.md)。
