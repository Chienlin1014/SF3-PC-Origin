# SF3-PC-Origin 對 saturn-recomp 硬體層的修改

來源：https://github.com/callumjenkins/saturn-recomp，commit c8b724dc8140431a21627fc4c8c98b75a5346ca7（MIT，見 LICENSE）。

`cdrom.cpp`、`cdblock.cpp`、`onchip.cpp`、`scudsp.cpp`、`machine.cpp`、`bios.cpp` 的部分修正參考過 [sfiii-native](https://github.com/mattkuhnQAAI/sfiii-native) v0.9.7 公開的修正（MIT，授權全文在 `docs/licenses/sfiii-native.txt`），以自己的寫法完成。

- 移到本專案的 `runtime/` 並改寫：`include/saturn/sh2.h`（現為 `runtime/include/saturn/sh2.h`，介面、記憶體讀寫與較長的指令大部分仍是原本的程式）、
  `src/core/core.cpp`（現為 `runtime/core/core.cpp`，記憶體輔助函式、校驗與模組查詢仍有原本的程式）。這些部分照 saturn-recomp 的 MIT 授權。
- 移除：`src/machine/tasks.cpp`、`src/stub`、`src/app/selftest.cpp`，由本專案的 `runtime/` 取代。
- 也移除沒有用到的部分：`src/host`（只留 `host.h`）、Dear ImGui、Inter、stb_truetype、minicoro、CMake 檔與測試，以及 GPL 授權的選用檔 `vdp1_raster_gpl.inc`。`THIRD_PARTY.md` 保留原文，其中提到這些檔案的段落在這裡不適用。
- `machine.cpp`：時間改以 CPU 週期計算；程式的執行、辨識與重新啟動改接本專案的分派核心。
- `onchip.cpp`：不使用 `__int128`（MSVC 沒有）。
- `app/main.cpp`：新增 `--interp-only`。
- `cdrom.cpp`：音樂軌改為按軌判斷（同一個 BIN 可以同時有資料軌與音樂軌），支援 CUE 的 `PREGAP`。
- `cdblock.cpp`：沒有自己答案的指令（`has_no_answer`）結束時一律回報目前的光碟狀態。問題是看 sfiii-native v0.9.7 的修正紀錄才知道的。
- `sound.cpp`：聲音使用自己的時鐘，遊戲倍速時音樂與音效維持原速。
- `machine.cpp`、`app/main.cpp`：接上本專案的視窗（`runtime/host/`）與 `--speed`、`--enemy-speed`。
- `onchip.cpp`：16 位元組 DMA 傳完整筆數；除法器以絕對值計算再補回正負號，溢位與 DVDNTUH/DVDNTUL 依硬體手冊。
- `video.cpp`：每條掃描線把暫存器交給本專案的 GPU 繪圖。
- `vdp1.cpp`：繪製、清除、CPU 寫入 framebuffer 時通知本專案的 GPU 繪圖；`video.cpp`：視窗畫面由本專案產生時不做軟體合成。
- `scudsp.cpp`：DMA 載入程式一律從第 0 格開始，DMA 後一格使用預先取出的指令（原本遊戲會停在戰鬥開場）；不做運算時 ALU 帶出 A；
  乘積跟著 RX、RY 即時更新；同一指令使用同一記憶庫只前進一次；DMA 完成後計數器前進（原本雷系法術背景是一片雜點）。
- `bios.cpp`：備份記憶體分成主機（32 KB）與記憶卡匣（4 Mbit）兩個裝置，存檔為 `SAVE.bup`、`SAVE-cart.bup`；容量不足、超出目錄、格式化的回應依規格修正。
- `machine.cpp`、`state.cpp`、`sound.cpp`：狀態檔可在本專案的分派核心存取（副 CPU 等待中也可以），以產品編號確認是同一片光碟，含音效時鐘；
  新增多點的 `--state-at A,B,...`，`--state-out` 路徑中的 `%` 換成 VBlank。
- `state.cpp`、`machine.cpp`、`bios.cpp`、`vdp1.cpp`：遊玩中的即時存檔與讀檔（F1／F2）：檔案先驗證再套用，兩顆 CPU 都放棄原本執行到的位置後接續；備份記憶體不跟著退回；`#` 換成第幾份。
- `video.cpp`、`scu.cpp`：DMA 的追蹤訊息附上 VBlank 與掃描線；`app/main.cpp`：新增 `--gpu-late-memory`。`video.cpp`、`app/main.cpp`：`--sixty 1` 時每格都交給 GPU 繪圖。
- `app/main.cpp`：新增 `--wide DOTS`；`machine.cpp`：寬畫面時主 CPU 花費的時間以 7/8 計，抵掉兩側多算的部分（4:3 時不變）。
- `app/main.cpp`：新增 `--lang`、`--font`，啟動時載入 `lang/`；`cdrom.cpp`：讀出的磁區先經過翻譯的圖檔替換；`state.cpp`：狀態檔多記錄翻譯讀到哪裡（可省略，舊檔仍可讀）。
- `mmio.cpp`：讀寫沒有裝置的位址不再中止，和主機一樣讀到空值並繼續，前幾次記在紀錄檔。
- `cdrom.cpp`：`cdrom_set_size` 可改寫目錄裡的檔案長度（翻譯的檔案變長、但不超出原本最後一個磁區時）；讀出的磁區另可換成特典光碟的頭像。
- `machine.cpp`：狀態檔記錄轉換來源的產品編號與版本；環境變數 `SF3_POLLS=檔案` 記下每次檢查時主 CPU 的位置，用來找兩次執行從哪裡開始不同。
- `vdp1.cpp`：CPU 直接寫進 framebuffer 的點，只有在畫面寬度以內的才交給我們的繪圖。遊戲把右側看不見的部分當暫存記憶體，寬畫面不能把它顯示出來。
- `scsp.cpp`、`sound.cpp`、`host.h`：混音到輸出全程 32 位元浮點，不在 16 位元處截平，改由本專案的 `limiter.h` 在輸出前平滑壓低（音量先套用）；
  反向播放取樣時的內插改用正確的鄰點；還有聲音的聲道被停掉、換成別的聲音時在約 1 毫秒內收尾；起音途中放開時從同樣的響度接續；`--wav` 也經過同一個限制。
- `state.cpp`：載入狀態後重新辨識記憶體裡的程式（`sh2_forget`）。
- `cdrom.cpp`、`saturn.h`：`cdrom_keep` 在背景把映像檔讀進記憶體，記憶體不足時只預讀或歸還。
- `cdblock.cpp`：讀資料的速度可提高（`sf3_disc`），播放途中改變也不會跳段。
- `machine.cpp`、`main.cpp`：主 CPU 的速度可提高（`sf3_cpu`、`--cpu 百分比`）；`video.cpp`：環境變數 `SF3_FIELDS=檔案` 逐格記下畫面更新、所花時間、倍速與輪到誰。
- `machine.cpp`：在 Windows 上副 CPU 改用同一條執行緒的 fiber，不再每次交接都喚醒另一條執行緒（有些戰鬥因此省下兩成時間，3 倍速才跟得上）；`smpc.cpp`：`smpc_held` 告訴倍速現在按著什麼。
- `cdblock.cpp`：每個磁區傳完時告知分派核心（`sh2_arrived`），由此知道哪個程式載入到哪裡；`cdrom.cpp`：`cdrom_files` 列出光碟根目錄的檔案位置。
- `cdrom.cpp`：`cdrom_give_room` 讓光碟上的檔案有更大的空間（位置放在光碟結尾之後），讀取當下可依條件換成另一份內容；`main.cpp`：啟動時載入 `games/*.blood`。
- `scsp.cpp`：第三部的海浪聲（音高與音量都隨雜訊大幅跳動的那一種音源）改為每個取樣都用新的亂數，並隨浪的起落調整高頻，聽起來是海浪而不是沙沙聲；其他聲音不變。
- `app/main.cpp`：新增 `--texture 0-2`（3D 模型的貼圖）。
