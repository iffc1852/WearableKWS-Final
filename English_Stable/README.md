# M19 Family20｜英文展示版

老師要重現的程式位於 [app](app/)。本目錄名沿用 English_Stable，用來識別交付主線，並不保證全部功能通過驗收。不要直接從 app 用預設旗標建置，預設會停用 Telegram。

[Windows 建置](../docs/WINDOWS.md) · [新板設定](../configs/README.md) · [寫入和驗收](../docs/FLASH.md) · [20 詞表](COMMAND_LIST.csv) · [實機紀錄](../RESULTS.md)

## 如何認出這一版

1. XIAO ESP32S3 Sense，8 MiB Flash、8 MiB Octal PSRAM。PDM CLK GPIO42、DIN GPIO41，16 kHz 單麥克風。ESP-IDF 5.5.6、ESP-SR 2.6.1、mn7_en。
2. [main.c](app/main/main.c) 登錄 ID 1 I NEED HELP、2 CALL MY FAMILY、3 HELP，另有 17 個需求、危險與不當用語命令。沒有獨立 STOP 或 YES 命令。保留 VAD Shadow 觀察，filter_enabled=0。
3. [platform.c](app/components/m16/platform.c) 的即時通道僅在已設定、在線及時間可信時入列，佇列深度 4。全部 20 詞都可能發 Telegram。辨識 ID 4～20 經 [映射](app/components/m16/include/m19_notify_policy.h) 跳過保留的中文列舉。全域冷卻 2 秒，沒有小時或每日硬上限。斷線事件不補送。CALL MY FAMILY 不會撥電話。
4. 英文工程的 CMake 預設根目錄沿用開發時的層次，移動後必須指定 WKWS_ROOT 指向包含 firmware 的交接根目錄。使用[完整建置命令](../docs/WINDOWS.md)。輸出名稱沿用 wkws_m15_mn7_en.bin，不能靠檔名區分 M18 與 M19。

## 原始建置檔指紋

|app/build 下的相對路徑|bytes|SHA256|
|---|---:|---|
|bootloader/bootloader.bin|20480|85ba17a1cf54def71557aa7926cf311cc9d494cda0658af5f1b9522b09c3d30c|
|wkws_m15_mn7_en.bin|1865424|05157fa095e46874c585a8aa3f1ef547d03484289dc348a9ca926d5db2a78342|
|partition_table/partition-table.bin|3072|60971245ef33af5cf3b5d60e6082c22b117d74f22c1280b1b6259e3d76cfa101|
|srmodels/srmodels.bin|2761093|ee88ff4b7ab3bf2cdbbf2ebb2aa4b707b33d5c7058d6b8ad15de79a20ea5b583|

本機最後的 App 和部署讀回雜湊相同。分區表及模型也與寫前讀取相符。當次只寫 App，未把表中 Bootloader 寫入原板。新板需要自行建置四份映像。編譯時間和路徑可能令 App 雜湊不同，請核對本次建置與本次讀回。若模型包排序改變，以 [六個索引項目](model_files.json) 的名稱、長度及內容雜湊逐項比對。此處沒有預編譯 Release、憑證或私人 NVS。
