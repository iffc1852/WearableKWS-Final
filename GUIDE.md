> 本頁僅限 M19 Family20 已配置板。全新板請改讀 [英文三詞新板手冊](docs/WINDOWS.md)。

# 建置與操作手冊

## 1　準備版本固定的環境

原開發環境為 Windows 搭配 WSL。以下在已安裝 ESP-IDF 5.5.6、ESP32-S3 工具鏈和 Python 虛擬環境的 Bash 執行，從本資料夾根目錄開始。先依實際安裝位置調整匯出腳本。這是供讀者使用的操作說明，結案整理未重新編譯。

```bash
. "$HOME/esp/esp-idf/export.sh"
idf.py --version
ROOT="$PWD"
```

主工程關閉 Component Manager，直接尋找 firmware/software_app/managed_components。先在獨立暫存專案使用隨附的 manifest 與 lock 取得相依元件。需要網路。目標目錄應原先不存在，已有元件時先核對版本，勿疊寫。

```bash
DEPS="$ROOT/firmware/software_app"
TMP="$(mktemp -d)"
cd "$TMP"
idf.py create-project deps
cd deps
cp "$DEPS/main/idf_component.yml" main/
cp "$DEPS/dependencies.lock" .
IDF_COMPONENT_MANAGER=1 IDF_TARGET=esp32s3 idf.py reconfigure
cmp dependencies.lock "$DEPS/dependencies.lock" || exit 1
test ! -e "$DEPS/managed_components" || exit 1
cp -a managed_components "$DEPS/"
cd "$ROOT/artifacts/m19/family20/app"
```

預期 ESP-SR 2.6.1、esp-dl 3.3.15、dl_fft 0.8.0、esp_new_jpeg 1.0.2、cJSON 1.7.19~2。若鎖檔改變，先查版本差異。維持資料夾相對位置。可在新目錄以隨附 sdkconfig 及 sdkconfig.defaults 檢視 ESP32-S3、8 MiB Flash、Octal PSRAM、英文 MN7、USB Serial/JTAG 與 partitions_candidate.csv。

## 2　編譯範例

```bash
idf.py -B build -D M17_RUNTIME_NO_SEED=ON -D M19_PCM_REPLAY=OFF -D M19_VAD_SHADOW=ON -D M19_DIAG_NO_TELEGRAM=ON build
sha256sum build/wkws_m15_mn7_en.bin
```

保留舊專案輸出名稱。NO_SEED 必須為 ON。上述診斷範例禁止出站，和已部署版的 NO_TELEGRAM=OFF 不同，雜湊不應直接套用。隨附工程未提供 Wi-Fi 或 Bot 私密值。設定來源為板上 m17safe 的 m17cfg_v1/active，包含 SSID、密碼、Bot Token 與目標對話識別。公開版不含首次設定工具，空白板無法只靠此 App 完成連網通知。正式 Bot 輪換沒有驗收證據。

## 3　既有相容裝置的 App-only 燒錄說明

僅供已授權操作者日後參考。先關熱點、關監控，核對板子、8 MiB 容量、安全狀態、現行分區及英文 MN7 映像。完整備份兩份並比對，放在存取受限的私有位置。若缺模型、分區不符、無備份或為空白板，停止。不要執行全套 flash 或 erase。

| 區段 | 位址（含尾端） |
|---|---|
| Bootloader、分區表 | 0x000000–0x008FFF |
| 舊 NVS、PHY、封存資料 | 0x009000–0x10FFFF |
| 唯一可更新的 App | 0x110000–0x30FFFF |
| 英文模型 | 0x310000–0x60FFFF |
| m17safe | 0x610000–0x61FFFF |

App 不得超過 2 MiB。以實際檔案長度向上取整至 4096 位元組計算擦寫終點。歷史 Family20 為 0x110000–0x2D7FFF。以下為已確認 ROM 下載模式、使用 esptool 4.x 介面時的步驟示意，先設定 PORT 及獨立受限的 READBACK 輸出路徑。其他版本依該版說明核對參數。不要對結案裝置執行。

```bash
APP=build/wkws_m15_mn7_en.bin
N=$(wc -c < "$APP")
test "$N" -gt 0 && test "$N" -le 2097152 || exit 1
test ! -e "${READBACK:?}" || exit 1
python -m esptool --chip esp32s3 --port "${PORT:?}" --before no_reset --after no_reset write_flash 0x110000 "$APP" || exit 1
python -m esptool --chip esp32s3 --port "$PORT" --before no_reset --after no_reset read_flash 0x110000 "$N" "$READBACK" || exit 1
cmp "$APP" "$READBACK" || exit 1
```

上例只比對 App。另核對保護區與備份一致才可正常開機。失敗即停，不自動重刷。回復需另行核准，確認 App、模型與設定相容性，切勿以歷史備份整片覆寫。

## 4　操作及排錯

- 正常供電後，使用 115200 baud 監看 USB Serial/JTAG。檢查 WK_M15_COMMAND、READY、WK_M15_RES、WK_M15_AFE_DIAG，觀察 captured、fed、fetched 是否持續成長。先在離線模式隔開數秒說一次指定語句。
- 連網展示需已授權的出站版本、既有測試設定與收件人同意。開啟 iPhone 個人熱點及最大化相容性，檢查 IP、時間同步與 HTTPS 狀態。環境音也可能發送，結束即關閉熱點。
- 找不到元件時檢查 managed_components 的位置和版本。收音停止時比對 queue_drop、gaps、infer_errors、fault_code。Telemetry mismatch 需保留出錯那一行各欄位，不能推定四項均故障。
- 沒收到訊息時，依序檢查診斷旗標、設定載入、熱點、時間、冷卻與過期狀態。HTTP 成功和接收端確認分開記錄。不得貼出完整請求網址或憑證。

## 5　依賴與授權

本倉庫保留 M19 使用的組件名稱與相對路徑。部分名稱含舊里程碑編號，仍為目前 CMake 工程依賴。依賴版本見 [dependencies.lock](firmware/software_app/dependencies.lock)。

| 元件 | 本機授權依據 |
|---|---|
| ESP-SR、esp_new_jpeg | ESPRESSIF MIT License，限 Espressif 產品使用，詳各自 LICENSE |
| esp-dl、cJSON | MIT，見各自 LICENSE |
| dl_fft | 元件 idf_component.yml 標示 MIT |

ESP-IDF 工具鏈和上述第三方元件由使用者另外安裝。英文發音轉換參考 CMUdict，未收錄字典或訓練資料。重新散布第三方程式或模型前，請查閱各版本授權並保留規定的著作權及授權聲明。此處沒有對第三方資產另行授權。
