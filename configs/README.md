# 教師自備設定｜不使用學生的帳號或憑證

M19 Family20 沿用 m17safe 格式。設定與 M18 備用版的結構、校驗及載入邏輯相同；不代表可用整個映像覆蓋已使用的板。20 詞均可能出站，包括不當用語。只做英文收音時直接跳過本頁。控制板的 m17safe 沒有設定時，背景設定工作可能顯示 pop_missing。主程式另行啟動收音，請看 READY 及計數。不要嘗試以學生的 PoP 或 Seed 補齊。

## 取得自己的測試資料

1. 建立只供測試的 2.4 GHz 熱點。iPhone 的 SSID 對應裝置名稱，可開最大化相容性。準備完關閉熱點。建議短英文名稱，SSID 1–32 UTF-8 bytes，密碼 8–63 bytes。
2. 教師以自己的 Telegram 在官方 [BotFather](https://t.me/BotFather) 執行 /newbot，保存 Token 於密碼管理器。只給測試私人 Chat 使用，勿把 Token 放進瀏覽器網址、命令、Git、聊天或截圖。在 Telegram 對該新 Bot 傳送 /start。
3. 私人 Chat 使用正數 ID。若未知，僅對沒有其他輪詢程式或 webhook 的自有新 Bot，在本機互動式 Python（先執行 `python`）貼入下段，按提示私下輸入。只讀 [getMe、getWebhookInfo、getUpdates、getChat](https://core.telegram.org/bots/api)。不帶 offset，不印原始回應。僅查單一私人 /start，若無或多個候選就停止。此段由教師本人操作，只有本機短暫顯示自己的 ID，請關閉共享畫面與終端紀錄。

```python
import getpass, http.client, ssl, json
def lookup():
    key=getpass.getpass("Bot token: ")
    def api(method,arg=""):
        h=http.client.HTTPSConnection("api.telegram.org",timeout=10,context=ssl.create_default_context())
        try:
            h.request("POST","/bot"+key+"/"+method,arg,{"Content-Type":"application/x-www-form-urlencoded"})
            r=h.getresponse()
            body=json.loads(r.read(1048576))
            if r.status!=200 or body.get("ok") is not True: raise ValueError()
            return body["result"]
        finally:
            h.close()
    try:
        print("Bot",api("getMe")["username"])
        if api("getWebhookInfo")["url"]: return print("Webhook active. Stop.")
        msgs=[u.get("message",{}) for u in api("getUpdates")]
        ids={m["chat"]["id"] for m in msgs if m.get("text")=="/start" and m["chat"]["type"]=="private"}
        if len(ids)!=1: return print("No unique chat. Stop.")
        c=api("getChat","chat_id="+str(ids.pop()))
        if c["type"]=="private": print("Check recipient locally",c.get("first_name"),c.get("username"),c["id"])
    except Exception:
        print("Lookup stopped. Check network, bot and recipient.")

lookup()
exit()
```

核對 Bot 名稱和收件人確為本人。陌生帳號或未確認不得繼續。不可在 Codex 裡輸入或讓代理讀取上述資料。

## 只在教師電腦製作新板專用映像

本工具依 [Family20 設定定義](../English_Stable/app/components/m16/m17_policy.h)、m17_policy.c 和 m17_softap.c 整理，未在實機驗證。格式為小端 272 bytes，magic 0x4D313743，FNV-1a 校驗範圍從位移 8 開始，UTC 毫秒位移 264。NVS 中只有 m17cfg_v1/active，沒有 rot_sel、seed_try、歷史事件或配額。執行前校正電腦時鐘。以下在 ESP-IDF PowerShell 執行，資料夾必須在倉庫外、未同步、受限存取，建議使用磁碟加密。

```powershell
$Private=Join-Path $env:LOCALAPPDATA 'WearableKWS-Private'
if(Test-Path $Private){throw 'Existing directory. Inspect privately; never overwrite.'}
New-Item -ItemType Directory $Private | Out-Null
$Me=[Security.Principal.WindowsIdentity]::GetCurrent().Name
icacls $Private /inheritance:r /grant:r "$($Me):(OI)(CI)F"
if($LASTEXITCODE){throw 'ACL failed'}
python -m esp_idf_nvs_partition_gen generate --help
if($LASTEXITCODE){throw 'Check IDF Python environment'}
python "$Root\configs\prepare_new_board.py"
if($LASTEXITCODE){throw 'No verified settings image'}
```

先輸入 FAMILY20 確認新板用途，再依序輸入 SSID、密碼、測試 Token 及私人 Chat ID，輸入時均不回顯。工具只呼叫 IDF 的 [NVS 產生器](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/storage/nvs_partition_gen.html) 生成 65,536 bytes，不開 COM。成功僅證明檔案結構基本檢查通過。沒有線上驗證。

**風險**　輸出 m17safe.bin、暫存 CSV 及裝置上的 NVS 均可還原秘密。暫存目錄正常退出會清理，異常中斷可能殘留。若瀏覽、複製或遺失裝置造成外洩，撤銷自己的測試 Token 並換熱點密碼。不要交回檔案。只能用在已確認全空的 m17safe。任何非空分區都不能用此檔覆蓋。
