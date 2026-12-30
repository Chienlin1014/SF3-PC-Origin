# SF3-PC-Origin

繁體中文｜[日本語](README.ja.md)

把玩家自己的《Shining Force III》三部曲與特典光碟（日文原版光碟或映像檔）轉成 Windows 原生程式。非官方，與 SEGA 無關；不是新作，是讓原本的遊戲能在 PC 上玩。需求見 [REQUIREMENTS.md](REQUIREMENTS.md)，製作過程見 [ROADMAP.md](ROADMAP.md)。
轉換後的程式碼含有遊戲內容，只留在 `build/`，不可散布。

## 遊玩

玩家請到 [Releases](https://github.com/Chienlin1014/SF3-PC-Origin/releases) 下載壓縮檔，解壓縮後看「使用說明.txt」（日文版是「使い方.txt」）。

給玩家的版本由 `tools/package.py`（自用可加 `--pictures`，帶入中文標題卡）組成 `dist/SF3-PC-Origin/`，說明在 `docs/player/`（中文 `使用說明.txt`、日文 `使い方.txt`）：執行 `SF3-PC-Origin.exe`，每一片用自己的光碟或 .cue 映像檔轉換一次，之後直接開始。
玩家的電腦不需要開發工具：轉換程式把 SH-2 直接轉成 x64 機器碼（`games/scNjp.sf3`），附帶的 Python 只負責轉換。
開發時也可以直接執行 `build/scNjp/scNjp.exe`（C++ 版）。設定存在程式旁邊的 `settings.ini`，存檔在 `saves/`（四片共用，特典的特別戰鬥也讀第三部的存檔，進度繼承因此能用），截圖在 `screenshots/`。

| 動作 | 鍵盤 | 手把（按鈕以 Xbox 稱呼，其他依位置對應） |
|---|---|---|
| C 鍵（確定） | C、空白鍵 | A |
| B 鍵（取消） | X、倒退鍵 | B |
| A／X／Y／Z 鍵 | Z／A／S／D | X／LT／Y／RT |
| L／R 鍵 | Q／W | LB／RB |
| 移動 | 方向鍵 | 十字鍵、左搖桿 |
| 開始 | Enter | Menu |
| 切換倍速（最高 3×，音樂維持原速） | Tab | 按下右搖桿 |
| 遊戲內選單 | Esc | 檢視鍵 |
| 全螢幕／截圖 | F11／F12 | |
| 即時存檔／即時讀檔 | F1／F2 | （可自行指定） |

遊戲內選單分成遊戲、畫面、速度與聲音、語言與字型、數值與難度、按鍵六個分頁，用 Q／E（手把 LB／RB）或滑鼠切換；最下面一行說明選到的項目，標著「原版」的就是和原版相同的設定。
程式：`runtime/host/menu.cpp`（分頁與操作）、`pen.cpp`（與按鍵設定共用的繪圖）；測試：`tests/menu.py`（各種視窗大小的畫面、文字有沒有超出或重疊、每項設定用鍵盤與滑鼠都能改）。

都能在「按鍵」選單的「按鍵設定…」改，鍵盤與每一種手把各有自己的設定。
支援的手把：Xbox（XInput）、PlayStation（DualShock 4、DualSense）、Switch Pro、Joy-Con，以及其他 USB／藍牙手把。PlayStation 與 Switch 手把接上就能用，畫面顯示手把上印的名稱；按鈕依位置對應，所以 PlayStation 是 ✕ 確定、○ 取消，Switch 是下方的 B 確定、右方的 A 取消。
其他手把（例如 Saturn 造型的 USB 手把）先給一組常見的配置；按鍵不對就按 F3「依序設定」，照畫面提示逐一按下手把的按鈕，之後會記住。DualShock 3 要看 Windows 上的驅動程式；若同時開著 DS4Windows 這類轉換程式，請讓它隱藏原本的手把。
程式：`runtime/host/pads.cpp`（Windows 內建的 HID，每支手把一個等待資料的執行緒，不輪詢）、`input.cpp`、`keys_page.cpp`（設定畫面）；測試：`tests/pads.py`（用不存在的手把，不需要實體手把）。

畫面由自己的 GPU 繪圖產生（Direct3D 11，NVIDIA、AMD 皆可），內部解析度預設跟著視窗大小。
「畫面比例」預設 16:9：左右各多出 54 點，是遊戲真的多畫的場景（`runtime/core/hooks.cpp` 放寬遊戲自己的畫面外篩選），選單與對話框維持原位與原比例；影片、標題這類整頁的圖置中、左右留黑。可隨時切回 4:3，不影響存檔。
「語言」選單可隨時在繁體中文與日文（原版）之間切換，從下一句話起生效；選單與視窗的語言另外設定（繁體中文或日文，啟動畫面右上角的按鈕會兩者一起換），預設是繁體中文；玩家自己選了日文才會改用日文，之後就記住，不會自動切換。
日文介面的句子在 `runtime/host/ui_ja.inc`（中文原句對日文，程式用 `T(L"中文")` 查表，查不到就顯示中文），`tests/ui.py` 檢查有沒有漏掉的句子或不一致的格式；道具、魔法、職業的日文名稱在執行時從玩家的光碟讀出，不放在版本庫裡。
中文可以選字型：電腦裡的任何字型（預設微軟正黑體，由 GPU 以輸出解析度畫）或原版風格的點陣字，另有「字型加粗」。

開啟程式時會到本專案的發布頁查有沒有新版（可關閉），由玩家按下才更新：核對 SHA-256 後換上，新版無法啟動或途中中斷就還原（`runtime/native/update.cpp`，測試 `tests/update.py`）。
發布時版本寫在 `runtime/include/version.h`，`tools/package.py --zip` 產生的檔名不可更改。
人名在存檔裡一律是原版的日文編碼，兩種語言的存檔完全相同、可以互通；自己取的名字目前只能用取名畫面上的假名、英文與數字。
「貼圖（模型與地面）」可選原版（預設）、平滑（點與點之間漸層）、智慧放大（順著圖樣的輪廓重畫，線條乾淨、顏色分明），只影響立體的模型、場景、特效與有透視的地面、海面，文字、選單、頭像、平面的圖片與地圖上的人物不變（`runtime/gpu/vdp1.hlsl`、`vdp2.hlsl`，共用的濾鏡在 `smooth.hlsli`；遠處一個像素蓋住許多點時改取平均，測試 `tests/textures.py`；無視窗時用 `--texture 0-2`）。
「畫面更新」可選每秒 30 張（原版，預設）或每秒 60 張：遊戲的一切都依每秒 30 張計時，所以遊戲本身不變，由自己的繪圖在兩張之間補畫一張——模型與人物各走一半，地面、天空與捲動也跟著走一半；新的一張因此晚一格（1/60 秒）顯示。
鏡頭切換、換場、影片與對不上的形狀照原樣顯示；遊戲加速時不補畫（`runtime/gpu/between.cpp`，無視窗時用 `--sixty 1`）。
「水面修正」預設開啟：原版的船底永遠畫在海面前，看起來像浮在空中；開啟後水面下的部分會沉入海水（`runtime/gpu/water.cpp`，以貼圖內容辨認）。
「攻擊畫面填滿（去除上下黑邊）」預設關閉（原版）：攻擊畫面原本只露出一條（第一部 24 到 215 行，第二部 36 到 203 行，第三部與特典光碟 44 到 195 行），但遊戲其實把 240 行的天空、地面與模型都算好了，只在顯示時裁掉；開啟後由繪圖程式打開裁切，同一個鏡頭多看到上下的部分，地圖、城鎮、劇情與動畫不變，設定本身不寫進遊戲記憶體（`runtime/gpu/bars.cpp`；遊戲會略過完全落在窄帶外的多邊形，由 `runtime/core/hooks.cpp` 在原有的攔截點留下，不必重新轉換光碟；以攻擊畫面的程式 X014 辨認；無視窗時用 `--fill 0|1`，測試 `tests/fill.py [舊版.exe]`）。
存檔位置有兩個：主機記憶體（依部數約 5 到 9 份）與記憶卡匣（約 20 到 39 份），在教會「記録」時由遊戲詢問，檔案是 `saves/` 裡的 `SF3.bup` 與 `SF3-cart.bup`。
「即時存檔」（F1）把整台機器當下的狀態存成 `saves/quick/` 裡的檔案，戰鬥、對話、動畫中都可以；F2 立刻回到那一刻，關掉程式後仍可讀取。每部各一份，另外保留前一份（「遊戲」選單可讀）。它與遊戲自己的「記錄」分開：讀回時不會動到 `SF3.bup` 與 `SF3-cart.bup`。程式改版後舊的即時存檔可能不能再讀，長期保存請用遊戲內的記錄。做法在 `third_party/saturn-recomp/runtime/src/machine/state.cpp`，測試是 `tests/quick.py`、`tests/quick_keys.py`、`tests/quick_saves.py`。

倍速最高 3×，只在遊戲自己的場景有效，音樂與音效維持原速（聲音另有自己的時鐘）。按住按鍵的重複輸入依實際時間計算，每次按下方向鍵的最初一小段維持原速，所以輕按仍是走一步、選單動一格；電腦跟不上時倍速自動降低（`runtime/host/window.cpp` 的 `speed_choose`、`cpu_can`）。
「倍速」選單的「敵方回合加速」（關、1.5、2、3×，預設關閉）只在輪到敵人時加速，包含攻擊畫面與我方的反擊；我方回合、電腦操作的友軍、劇情對話與戰鬥結束後維持平常的速度。輪到誰直接看遊戲記憶體，不另外記錄（`runtime/core/turn.cpp`）。測試：`tests/speed.py`。

「減少停頓」讓主 CPU 在遊戲自己的場景以 Saturn 的 3 倍速計時（`runtime/host/window.cpp` 的 `sf3_cpu`；影片與標題不變，電腦跟不上時自動降低），縮短轉場與換人時畫面停住的時間；光碟資料也以 4 倍速送出，換場載入約縮短為三分之一；遊戲會把一些資料排到下次畫面更新時才複製到顯示晶片，接著就在同一塊記憶體準備下一張圖；CPU 太快會在複製前就蓋掉它（攻擊動畫的牆面因此出現雜色），所以有複製在排隊時回到原速（`sf3_copies_wait`）。關閉時與原本逐位元組相同。
光碟映像在背景放進記憶體（`cdrom.cpp` 的 `cdrom_keep`）；可用記憶體不足時只預讀接下來的 8 MB，中途變少就全部歸還。測試：`tests/pauses.py`。

同一位置會輪流載入許多程式。遊戲從光碟取出的每個磁區都會經過 `core.cpp` 的 `sh2_arrived`，由此記下哪個程式載入到哪裡；被蓋到的程式一律重新確認，優先採用紀錄上的那一個，並核對全部程式碼。沒有紀錄的情況（開機程式、剛讀回即時存檔）仍比對記憶體內容：較短的程式蓋不掉前一個較長程式的尾端，所以 `learn` 在確認某個程式時，另外記下能和其他程式分辨的位置，免得把新程式認成舊的（第二部樹海戰鬥開全體地圖會因此中斷）。測試：`tests/loaded.py`。
「數值」選單可在遊戲中調整經驗值、金錢、好感度、武器熟練度倍率、升級成長、敵人強度與持有金錢；其中「角色資料…」會另開視窗，可改每位角色的能力、屬性抗性、裝備、持有物、魔法、武器熟練度與友情值，裝備後的能力由遊戲自己的程式重算。第四個魔法原本只由武器決定，武器沒有附帶時可自選（存在名字欄位用不到的最後兩個位元組，`tune.cpp` 的 `unit_spells_keep` 每格補回）。「原版資料錯誤」預設修正：加洛修與巴納德的成長，以及敵人強度的順序（原版四片光碟的「較強」都比「非常強」更強）。「詛咒的武器與飾品」可設為無效（預設維持原版）：暫時拿掉記憶體中道具表的詛咒標記並清除同伴的詛咒狀態，不改光碟資料，敵人不受影響（`tune.cpp` 的 `curses_keep`）。經驗值最高 10×，每次行動仍最多 99 點、升一級；「場上角色經驗值都設為 99」只改戰場上還沒倒下的同伴（`tune.cpp` 的 `party_field`）。改到進度之前會先把存檔備份到 `saves/backup/`。

啟動畫面的「匯入存檔…」可以把 SSF（`Backup` 資料夾）與 Kronos（`bkram.bin`）的三部曲存檔帶進來，對方的檔案只讀不寫（`runtime/native/saves.cpp`、`saves_window.cpp`）。存檔內容三邊相同，不同的是外面的容器，以及中文化版改過的人名編碼；匯入時全部角色的名字換回原版的編碼。一律另存新編號，不覆蓋；模擬器的即時存檔（save state）不能轉換。測試：`tests/saves.py`、`tests/saves_window.py`。

### 隱藏挑戰：血雨部隊

第二部艾爾巴塞姆神殿之戰（`X1BTL218`）開始時，血雨部隊的國王會問要不要與他們為敵。選「否」就是原版；選「是」後六人解除原版的不受傷設定，可以打倒，並換上新的數值、魔法、必殺與特典光碟（沒有就用第三部）的造型。勝利條件不變，仍是打倒地下的假面邪教僧，六人不打也能過關。中文、日文模式都會問；「數值」選單可以關閉。

- 程式在 `runtime/core/blood.cpp`，掛鉤是 `games/*.json` 裡 `0B0000xx` 的鍵。造型由 `converter/blood.py` 從玩家自己的光碟取出，寫成 `games/sc2jp.blood`（含原遊戲的圖，不可散布）；沒有這個檔案時用原本的造型。
- 士兵、騎士、城堡在原版的指示是守住上層，而我方爬不上去。所以前面的人都倒下後，程式會讓下一位改追主角，一次一人，六人才都打得到。
- 只有我方的攻擊會傷到六人，否則敵人補上最後一擊，掉落物就沒了。各掉一件：國王 冷血戒指、主教 濕婆之劍、皇后 聖徒鐵錘、城堡 巨神戰斧、士兵 白銀長矛、騎士 零式羽翼。都是原版就有的物品編號，存檔不變，第三部與特典可以沿用。
- 冷血戒指的反擊率 +80 在原版第二部之後沒有作用（程式略過了這種加成）。現在六人戴的是 +80，我方戴的在第二部、第三部、特典都是 +20。

### 三部之間的差異（照原版保留）

- 導航（城鎮的 Z 鍵，列出地點並直接前往）第二部才加入，第一部沒有。A、C 調查，X 縮放，Y、L、R 視角，START 設定，三部相同。
- 同一個魔法在三部、在每個等級的畫面都可能不同。`tests/spells.py` 對三部各 24 種 × 4 級逐張與純直譯版比對，並輸出 16:9 總表。
- 特典光碟（`scpjp`，程式裡是 scenario 4）的程式載入位址與第三部相同，X002、X003 的內容平移過，所以另有自己的掛鉤位址；有專屬的 X1BTLP01～10（特別戰鬥）、KANSHO（角色鑑賞）等程式。測試時片號用 `P`。
- 進度繼承：前一部要存下「已通關」的進度，下一部開始時才會詢問；中途的進度不會被詢問。
- 各片的角色表、旗標、文字位址都不同：`games/scNjp.json` 的 `hooks`、`enter`、`memory` 以第三部的位址為名稱、對應到該片的位址，程式用 `sf3_at()` 換算。
環境變數 `SF3_SOFT=1` 改用硬體層的軟體畫面，找問題時對照用。

## 開發流程（第一部 GS-9175 V1.006、第二部 GS-9188 V1.003、第三部 GS-9203 V1.001、特典光碟 6106979 V1.000）

    python -X utf8 converter/convert.py games/sc3jp.json 光碟.CUE build/sc3jp/gen     # SH-2 → C++
    python -X utf8 build.py sc3jp                                                    # 編譯（VS 2022 Build Tools）
    bash run.sh sc3jp 輸出資料夾名 光碟所在資料夾 光碟.CUE --vblanks 1200 --input 900:START,905: --shot 1000

    python -X utf8 build.py native                                                   # 玩家用的程式 build/native/native.exe
    bash build/again.sh 3 執行過的資料夾 ...                                          # 併入 interpreted.txt 後重新轉換並編譯

執行後的 `interpreted.txt` 是沒轉換到、由內建直譯器代跑的位址；接在 convert.py 指令後面，就會記進 games/*.json，下次一起轉換。

## 檢查

先把放四個 .CUE（`SHINING_FORCE_3_1.CUE`、`_2`、`_3`、`_P`）的資料夾路徑寫進 `build/discs.txt`，測試工具由此找光碟。

- `tests/run_cpu.bat`：隨機程式，轉換碼、內建直譯器、另一套獨立直譯器三方比對。
- `build.py interp`：0 個轉換程式的純直譯版；和轉換版跑同一段，畫面與計數必須完全相同。
- `tests/play.py 起點 終點 長度 "20:C 60:UP@90 MASH:C:24"`：由狀態檔接著玩一段、存成新的狀態檔，縮圖總表在 `build/play/終點.png`。
  `SF3_EXE=interp/interp.exe` 改用純直譯版跑同一段；兩者的畫面與工作記憶體必須逐位元組相同。
- `tests/same.py`：8 個場景用轉換版與純直譯版各跑一次並比對（約 15 秒）。開機段（第 1500 格）與戰鬥段的工作記憶體固定差 74 與 9 位元組，是停在寫到一半的時機不同，前後一格都是 0。
- `tests/spells.py 片號`：每種魔法的每個等級，轉換版與純直譯版逐張比對，另輸出 16:9 總表 `build/spells_片號_N.png`。
- `tests/scenes.py`：由開場跳到該片的每一個場景，與純直譯版比對。第三部的 `AS_OKU`（78 號）與 `KANSHO`（166 號）是開發者留下的場景，沒有任何場景的出口（各 X1 程式 `0605E018` 指向的表）通往它們，不算錯誤：前者的地圖缺了這種地圖必備的兩個區塊（第 16、19 塊），後者的程式是配合舊版 `1ST.BIN` 編譯的，有 32 個呼叫位址對不上。
  `build/again.sh` 認得新的進入點、改了 `games/*.json` 之後，舊的 `.sf3` 就不是最新的，要重新轉換再測。
- `tests/wide.py 總表名 54 狀態檔[:長度[:操作]] ...`：多個場景的寬畫面總表；`tests/widecmp.py 狀態檔 ...`：寬畫面中央與原畫面、更新節奏的比對。
  環境變數 `SF3_CULL=點數` 改放寬的距離並印出最多用了幾個繪圖指令（原版上限 1500，`runtime/core/room.cpp` 提高到 2000）；`SF3_ROOM=0` 維持原版上限，`SF3_ROOM_FIRST=100` 讓第 100 個以後的指令都放進額外空間（畫面必須相同），`SF3_CALLS=檔案` 統計各位址的執行次數。
- `tests/drive.py 程式 光碟.CUE 紀錄檔 "秒:按鍵 ..."`：操作真正的視窗。
- `tests/cast.py 法術:等級 ...`：施放任何法術的任何等級看演出（法術編號見檔案開頭）。

- `run.sh … --wide 54`：無視窗執行時的 16:9（預設 4:3）。
- `run.sh … --gpu-shots 倍率`：`--shot` 的畫面同時用自己的繪圖輸出 `gpu-N.png`；`tests/gpu_compare.py`、`tests/shapes_compare.py` 比對。
  `--gpu-soft-sprites` 多邊形改用硬體層的，`--gpu-hide 遮罩` 隱藏圖層。
  我們的繪圖在每格開始時取影像記憶體，軟體版在結束時取；加 `--gpu-late-memory` 才是相同時機。
- 著色器最佳化檢查：fxc 會把 `值 & (條件 ? 遮罩A : 遮罩B)` 編錯。改 `vdp1.hlsl`、`vdp2.hlsl` 後用 `/Od` 與 `/O1` 各編一份 .cso，
  以環境變數 `SF3_VDP1_CSO`、`SF3_VDP2_CSO`（絕對路徑）指定，兩者的畫面必須逐位元組相同。
  貼圖平滑與智慧放大是 `vdp1.hlsl` 加 `/D TEXTURE` 編的另一份（`SF3_VDP1_SMOOTH_CSO`），地面是 `vdp2.hlsl` 加 `/D TEXTURE`（`SF3_VDP2_SMOOTH_CSO`）；它的顏色是連續值，兩者可差幾個點、每色 2 以內的捨入。
- `tests/textures.py`：四片的戰鬥、地圖、城鎮與選單：貼圖設為原版時與 1.9.0（`build/native/native190.exe`，或以參數、環境變數 `SF3_OLD` 指定的程式）逐點相同，另外兩種只改到立體模型與有透視的地面（約 30 秒）。
- 環境變數 `SF3_GPU_TIME=1`：`--gpu-shots` 時印出 VDP2 那一段的繪圖時間（毫秒）。
- `tests/lightning.py [種子] [程式.exe]`：第一部最終戰，亞羅杭特的閃電打完六名隊員後，畫面要能正常結束（v1.11.2～v1.16.0 會停住，見 `runtime/core/loader.cpp`）。
- `tests/boxes.py [舊版.exe]`：四片攻擊畫面裡滑入滑出的訊息框，每一格的藍底都要在外框裡；靜止的畫面與開關中的對話框和舊版（預設 `build/native/base.exe`）逐點相同（約 45 秒）。
- `tests/sixty.py [場景 ...] [--worst N | --torn N]`：補畫的準確度：取遊戲連續三張 A、B、C，用 A 與 C 補出中間一張，和真正的 B 比誤差（對照：直接重複 A），另算實際補畫的圖裡附近兩張都沒有的顏色（破洞、裂縫）；總表在 `build/play/sixty.png`（約 40 秒）。
- `tests/convert_all.py`：啟動畫面的「全部轉換…」（`runtime/native/launcher.cpp`）：操作真正的程式，結果與逐片轉換逐位元組相同，另含重複、外來與損壞的映像檔、取消、關閉視窗、換片（約兩分鐘，需要 `dist/SF3-PC-Origin`）。
  不用真的光碟機：`SF3_TEST_DRIVES=資料夾|資料夾` 以放著 .cue 的資料夾代替光碟機，`SF3_LAUNCHER_ALL=映像檔|映像檔` 等於在對話框裡選好。

## 翻譯

`lang/` 的檔案編譯時會複製到程式旁邊的 `lang/`，少了它們遊戲就是日文版：

- `sc3jp.zh-TW.txt`：UTF-8 譯文，一行一句，可用記事本改，重開遊戲生效。`{..}` 是遊戲的控制碼，要保留。`[*]` 是各檔共用的句子，`[檔名 大小 CRC]` 是該檔不同的句子，`[names]` 是人名對照。
- `font12.bin`：12×12 點陣字（Fusion Pixel，OFL 1.1）。`sc3jp.pic`：章節標題卡（特典是選單）與原版不同的部分，含原遊戲的圖，不在版本庫裡；沒有它時標題卡維持日文，其餘不受影響。
- 由 `SF3_TC_Patch` 產生：`converter/lang.py`（同時與補丁的成品逐碼核對）、`converter/font12.py`、`converter/pictures.py`。
- 譯文以陳志東的譯本為底，三部 16,509 句與特典獨有的 239 句已對照日文逐句校訂、統一為台灣用語：`converter/retold.tsv` 是重譯的句子（以補丁原句的 CRC 為鍵），`converter/wording.py` 是其餘句子的用詞規則。底稿在部分檔案裡留空的名稱表，由 `lang.py` 以「同一句日文」在其他檔案或光碟的譯文補上。
- 對話框一行可放 24 個全形字、一頁三行；目前最長 21 字。

執行時（`runtime/core/text.cpp`）從遊戲取字的地方換成我們的字，遊戲記憶體裡的日文不動。無視窗時用 `--lang 1`、`--font 字型名`。

## 遊戲程式裡的掛鉤

`enter` 列出的位址在該指令之前呼叫 `sh2_enter`，可以代替整個函式（翻譯用）。
`games/*.json` 的 `hooks` 列出位址，轉換器在該指令之後呼叫 `sh2_hook`（`runtime/core/hooks.cpp`）。只改暫存器、不改遊戲記憶體，所以能隨時開關。

## 目錄

`converter/` 轉換器；`runtime/core` 分派核心（部分來自 saturn-recomp）；`runtime/host` 視窗、手把、聲音；`runtime/gpu` 自己的繪圖；`games/` 各光碟的載入位址；
`third_party/saturn-recomp/` 硬體層（MIT，修改列在 CHANGES.md）。

## 需要什麼

玩：Windows 10／11（64 位元）、支援 Direct3D 11 的顯示卡、自己的日文版光碟或映像檔。
編譯：Visual Studio 2022（或 Build Tools）的 C++ 工具、Python（開發時用 3.14）。版本庫裡沒有任何遊戲的程式、圖像、音樂或影片，也沒有轉換後的檔案；請不要散布 `.sf3`、`.faces` 與 `build/scNjp/` 的內容。

尚未測試：AMD 顯示卡、含音樂軌的實體光碟機讀取（映像檔與掛載的光碟機已測）、由人從頭玩到尾。

## 授權與來源

本專案自己寫的程式（`converter/`、`runtime/`、`tools/`、`tests/`、`build/`、`build.py`、`games/` 與說明文件）以 [MIT 授權](LICENSE) 開源。
MIT 授權**不包含**下列內容，它們照各自的授權，或屬於各自的權利人：

- 《Shining Force III》的著作權屬於 SEGA。這是非官方的愛好者專案，與 SEGA 無關。
- `third_party/saturn-recomp/`：[saturn-recomp](https://github.com/callumjenkins/saturn-recomp)（MIT，Saturn 硬體層），我們的修改列在該資料夾的 `CHANGES.md`；`runtime/include/saturn/sh2.h` 的大部分與 `runtime/core/core.cpp` 的一部分也來自它；其中的 Musashi、SoftFloat、MAME SCSP 部分見 `THIRD_PARTY.md`。
- [sfiii-native](https://github.com/mattkuhnQAAI/sfiii-native)（MIT，SFIII Native contributors）：另一個《Shining Force III》PC 版專案。修正硬體層的問題（光碟讀取、DMA、除法器、SCU DSP、備份記憶卡匣）時參考過它公開的修正，授權全文在 `docs/licenses/sfiii-native.txt`。轉換器、繪圖、翻譯與介面是本專案自己做的。
- `tests/oracle/saturnrecomp/`：saturn-recomp（MIT）的 SH-2 直譯器，只用來測試。
- `lang/font12.bin`：[Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font)（SIL OFL 1.1，見 `lang/font12-OFL.txt`；它收錄的 Ark Pixel、Cubic 11、Galmuri 授權在 `docs/licenses/`）。
- 繁體中文譯文（`lang/*.zh-TW.txt`、`converter/retold.tsv`，以及 `runtime/native/save_names.inc` 裡的中文人名）以陳志東的中文化為底，2026 年對照日文重新校訂。原譯的權利屬於原譯者，請勿用於商業用途。
