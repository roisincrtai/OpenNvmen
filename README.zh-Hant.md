<p align="center"><b>示範影片：</b><a href="https://youtu.be/LwQSCOnUaLA">https://youtu.be/LwQSCOnUaLA</a></p>

<p align="center"><a href="README.md">English</a> | <a href="README.fr.md">Français</a> | <a href="README.zh-Hans.md">简体中文</a> | <b>繁體中文</b> | <a href="README.ja.md">日本語</a> | <a href="README.ko.md">한국어</a></p>

<p align="center"><img src="logos/01.svg" alt="Open Nvmen" width="200"></p>

# Open Nvmen 聖靈引擎

Open Nvmen（聖靈引擎）是一款通用的開源 2D/3D 遊戲引擎，用 C++20 從零寫成，macOS 上的宿主層使用 Swift。

## 示範及其測試內容

上面的影片是 **Resonance**（`samples/resonance`），這是對整個引擎的第一次長時間測試。影片由引擎自己錄製，在一台 Apple M4 Mac 上用 Metal 即時執行，解析度 2500 x 1406 像素，各分鐘的幀率在每秒 22 到 48 幀之間。**請戴上耳機**：聲音會在你四周移動。影片收錄了整部作品，從開場到最後一個音符，共十一分半鐘。

你站在一座被水淹沒的古羅馬神廟廢墟裡，周圍是八面巨鼓；其間你會十四次離開神廟，前往外面的世界。除了標誌和系統內建的字型，沒有任何圖片、模型或聲音是從檔案載入的：一切都由計算生成。

| 測試內容 | 在哪裡能看到或聽到 |
|---|---|
| **空間音訊** | 鼓、合唱、火焰和雷聲在聽者周圍各有位置，距離越遠到達越晚，掠過時音高會變化，轉頭時聽感也隨之改變；火焰繞著神廟一處接一處燃起，聲音也跟著繞行 |
| **程式碼生成的音樂** | 一份寫定的樂譜，八個完整樂章，約 12,000 個發聲事件，由合成的鼓、鐘、合唱、法國號和弦樂演奏，即時混音 |
| **水** | 神廟的水池倒映著鼓、火焰和天空，雨點、水滴和鼓擊都會在水面激起波紋；還有黃昏、正午、月光、風暴和黎明時的開闊海面 |
| **天空與光照** | 從夜晚到正午的太陽、月亮和雲，兩次黎明，以及在 95 至 330 km 高空捲曲飄移的北極光 |
| **陸地** | 22 km 範圍的晨光群山、沙漠和草原，越遠越簡化，四級級聯太陽陰影覆蓋其上 |
| **森林** | 八種樹木，由種子逐枝生長而成，高度、寬度、傾斜和樹齡各不相同，清晨翠綠，秋天金黃 |
| **火焰、風暴與太空** | 火焰、雨和閃電，以及一個帶著流星從天空墜落的星系 |
| **粒子** | 文字和標題由餘燼聚成，燃燒，然後隨風散去 |
| **錄製** | 引擎一邊播放，一邊自己寫出 MP4，畫面和聲音同步錄下 |

| | |
|---|---|
| <img src="doc/screenshots/resonance-temple.jpg" width="400" alt="神廟與其中的鼓和火焰"> | <img src="doc/screenshots/resonance-northern-lights.jpg" width="400" alt="夜色群峰上空的北極光"> |
| <img src="doc/screenshots/resonance-forest.jpg" width="400" alt="翠綠清晨的森林"> | <img src="doc/screenshots/resonance-autumn.jpg" width="400" alt="秋天的同一座山谷"> |
| <img src="doc/screenshots/resonance-falling-galaxy.jpg" width="400" alt="雨中，星系和流星墜向神廟"> | <img src="doc/screenshots/resonance-storm.jpg" width="400" alt="風暴海面上的閃電"> |
| <img src="doc/screenshots/resonance-moonlit-sea.jpg" width="400" alt="月光下的大海"> | <img src="doc/screenshots/resonance-dawn.jpg" width="400" alt="群山上的黎明"> |

驗證情況：`nvmen.sample.resonance.sound` 在沒有音訊裝置的情況下渲染整部作品，檢查響度、每個樂章是否完整，以及聲音是否隨轉頭而變化。畫面在 Metal 上由人眼評判。這個示範尚未在 OpenGL 上檢查過，它的程式測試 `nvmen.sample.resonance.metal` 和 `.opengl` 也還沒有執行過。想自己播放，請先建置引擎，再開啟 `build/unsigned/Resonance.app`。

## Starfarer：群星之間的一小時

**Starfarer**（`samples/starfarer`）跟隨一艘星際飛船航行一個多小時，途經 73 個真實存在的地點：從地球出發，飛越全部八大行星，穿過小行星帶、古柏帶和歐特雲，飛向其他恆星、星雲、黑洞、銀河系中心和其他星系，最後回到家園，迎來新的黎明。每到一處，螢幕上都會顯示地名，飛船日誌則記錄航行的天數、年數或光年數。飛船及其日誌均為虛構。畫面為電影效果而設計，並非按真實比例。

- **鏡頭**像拍電影一樣運動：從遠處的一個光點開始，飛越船身，貼著雲層和光環掠過，環繞飛船，落在後方，再回頭望去。
- **飛船**在 Metal 上使用光線追蹤：拋光的船板映出船身自己、行星、恆星和星系。`nvmen rays off` 可以關閉光線追蹤作對比。
- **音樂**《The Long Light》由 60 條音軌的管弦樂團演奏。每件樂器都在演奏的同時即時合成，並在您周圍的空間裡有自己的位置。
- **音效**根據運動計算：引擎、岩石和雷聲隨速度、距離和方向變化，掠過時音高隨之滑動。真實的太空是寂靜的，而這是一部電影。

| | |
|---|---|
| <img src="doc/screenshots/starfarer-earth.jpg" width="400" alt="飛船掠過地球"> | <img src="doc/screenshots/starfarer-asteroids.jpg" width="400" alt="穿越小行星帶"> |
| <img src="doc/screenshots/starfarer-saturn.jpg" width="400" alt="土星與土星環"> | <img src="doc/screenshots/starfarer-orion.jpg" width="400" alt="低飛掠過獵戶座星雲"> |
| <img src="doc/screenshots/starfarer-black-hole.jpg" width="400" alt="黑洞邊緣"> | <img src="doc/screenshots/starfarer-galactic-centre.jpg" width="400" alt="銀河系中心"> |
| <img src="doc/screenshots/starfarer-andromeda.jpg" width="400" alt="仙女座星系"> | <img src="doc/screenshots/starfarer-dawn.jpg" width="400" alt="新的黎明"> |

測試依據：`nvmen.sample.starfarer.metal` 和 `.opengl` 會執行程式，停在八個地點，檢查畫面、音樂的同步和鏡頭的運動；`nvmen.sample.starfarer.sound` 不經音訊裝置算繪音樂並進行測量。這些測試均已通過。目前還沒有人用耳朵完整評判過這一小時的音樂。OpenGL 上不使用光線追蹤。想自己播放，請先建置引擎，再開啟 `build/unsigned/Starfarer.app`。

## Jurassic：一億五千萬年前的日出

**Jurassic**（`samples/jurassic`，新增：畫面已逐張檢查，但還沒有人看過連續播放的效果）是一部三分半鐘的自然影片。四種確實生活在同一時代、同一地區的恐龍，腕龍、劍龍、橡樹龍和異特龍，穿行在河流平原上的針葉樹、樹蕨、蘇鐵和木賊之間。片中沒有任何下載的模型或錄音。

- **動物**全由程式碼產生：骨骼、肌肉、鱗狀皮膚、牙齒和骨板。牠們行走時每隻腳都踏實地面，體型依據化石。
- **叫聲**同樣由計算得出，連螽斯的鳴聲也依據一枚翅膀化石。片中沒有鳥鳴：那時幾乎還沒有鳥。
- **音樂**《First Light》專為本片而寫，由 Starfarer 所用的同一支 60 軌樂隊即時演奏。獵手怒吼時，音樂歸於寂靜。

| | |
|---|---|
| <img src="doc/screenshots/jurassic-dawn.jpg" width="400" alt="日出時河上的薄霧"> | <img src="doc/screenshots/jurassic-brachiosaurus.jpg" width="400" alt="仰視腕龍"> |
| <img src="doc/screenshots/jurassic-stegosaurus.jpg" width="400" alt="劍龍和牠的骨板"> | <img src="doc/screenshots/jurassic-herd.jpg" width="400" alt="水邊的橡樹龍"> |
| <img src="doc/screenshots/jurassic-eye.jpg" width="400" alt="異特龍的眼睛"> | <img src="doc/screenshots/jurassic-roar.jpg" width="400" alt="獵手怒吼"> |
| <img src="doc/screenshots/jurassic-flight.jpg" width="400" alt="獸群沿河奔逃"> | <img src="doc/screenshots/jurassic-morning.jpg" width="400" alt="巨獸走進晨光"> |

測試依據：`nvmen.sample.jurassic.valley` 檢查動物的體型、落地的腳不滑動、動物之間互不穿過、鏡頭路線、叫聲和音樂，已通過。檢查畫面的 `nvmen.sample.jurassic.metal` 和 `.opengl` 尚未執行。想自己播放，請先建置引擎，再開啟 `build/unsigned/Jurassic.app`。

## 引擎包含什麼

同一套程式碼庫包含：

- **兩個圖形後端**：Metal 和 OpenGL 4.1，共用一套介面；另有一個 CPU 光線追蹤器，每一張 GPU 畫面都以它為基準進行核對。
- **即時渲染**：基於物理的著色，支援帶貼圖的表面（反照率、法線、ORM 和自發光貼圖，mipmap 按 sRGB 正確生成，並使用各向異性過濾；貼圖可用 ImageIO 載入，也可由程式碼計算，後者已有十二種材質）；由烘焙天空提供的基於影像的光照；點光源、聚光燈、矩形和圓盤光源，使用黑體色溫，放入叢集式光源網格；帶 PCSS 柔和半影的四級級聯太陽陰影；局部光源的聚光燈陰影和立方體陰影。Metal 與 OpenGL 上的結果一致（[doc/render.md](doc/render.md)）。
- **光線追蹤**：光柵化、混合模式（追蹤陰影、反射、折射和一次反彈的間接光）以及完整的路徑追蹤。引擎使用自己的階層包圍盒（BVH），在 GPU 支援時使用 Metal 硬體光線追蹤，並帶有時空降噪器。任何 3D 場景都可以透過 `scene.tracing` 或 `light` 指令開啟，Metal 和 OpenGL 均可：既可以得到太陽和燈具的軟陰影、環境光遮蔽、帶光照探針快取的一次反彈間接光以及反射，全部在正常的一幀之內完成降噪；也可以得到整個場景的路徑追蹤畫面。`nvmen.light.tracing` 以 CPU 結果為參考，檢查追蹤得到的陰影、遮蔽、滲色和反射，GPU 測試再拿兩個後端與它對比；在最近一次執行中，CPU 測試和 OpenGL 測試通過，Metal 測試有兩項檢查失敗（[doc/light.md](doc/light.md)）。
- **程式化世界與特效**：地形、風浪、水、雲、大氣和太空場景，還有熔岩、粒子、體積效果、閃電、熱浪扭曲和星系合併，都由小型配方計算得出；此外還有北極光、墜落的星系、火焰、在水面打出圈圈漣漪的雨、由種子長成的八種樹木，以及由餘燼聚成的文字（[doc/effects.md](doc/effects.md)）。
- **粒子系統**：GPU 上的發射與回收；力場（吸引子、渦旋、旋度雜訊、風體積、阻力）；隨生命週期變化的顏色、大小和旋轉；死亡和碰撞時觸發的子發射器；與平面、球體、盒體、距離場和場景深度的碰撞；按深度排序、受光照並帶自陰影的柔和煙霧；帶動態模糊的火花；基於位置的流體與螢幕空間液面；N 體引力和群集行為。Metal 和 OpenGL 均支援。
- **物理**：帶接觸、摩擦和休眠的剛體；可由任意凸體組合的複合形狀；帶限位、驅動和摩擦的錐形扭轉關節和六軸關節；可斷裂並回報斷裂力的關節；由動畫骨架建立的布娃娃，既可癱軟，也可跟隨動畫；射線、形狀投射和重疊查詢，觸發器以及膠囊體角色；在工作系統（job system）上平行求解物理島，結果與單執行緒逐位元一致；還可為剛體、接觸點和關節繪製除錯線（[doc/physics.md](doc/physics.md)）。
- **柔體**：XPBD 布料，支援自碰撞、風和空氣阻力；繩索；四面體果凍體。固定點和附著點與剛體雙向耦合（[doc/physics.md](doc/physics.md)）。
- **2D 物理**：圓、膠囊和圓角多邊形；可斷裂的旋轉、平移、焊接、距離和滑鼠關節；休眠、感測器、射線投射和形狀投射；以及能處理斜坡、台階、平台和推動的 2D 角色（[doc/physics.md](doc/physics.md)）。
- **載具**：射線投射車輪，彈簧加阻尼懸吊，防傾桿，帶滑移和摩擦圓的魔術公式輪胎，煞車與手煞車，引擎扭力曲線和自動變速箱。
- **動畫**：骨架、動畫片段、混合與分層、狀態機、反向運動學和蒙皮（[doc/animation.md](doc/animation.md)）。
- **導航**：轉向行為；由三角形和高度場建立的導航網格（體素化，按坡度、台階和淨空高度過濾，按代理半徑腐蝕，劃分單調區域，生成凸多邊形），分塊儲存，可在執行階段圍繞障礙物重建分塊，並有用於跳躍、梯子和門的網格外連結；網格上的路徑查詢：帶區域成本的 A*、可穿過網格外連結的漏斗路徑、射線投射、最近點以及沿牆滑動；群眾代理，帶路徑走廊、互惠速度障礙避讓、分離，以及網格外的跳躍、梯子和門；方格尋路，包括 A*、跳點搜尋、視線偵測、平滑和流場，另有路點圖（[doc/navigation.md](doc/navigation.md)）。
- **AI**：行為樹（帶記憶和反應式的序列與選擇節點、平行節點、裝飾節點、黑板）、帶回應曲線的效用選擇以及狀態機，全部可從 JSON 載入（[doc/navigation.md](doc/navigation.md)）。
- **空間中的聲音**：聲音可跟隨節點、實體、光源、粒子發射器或攝影機，無需編寫遊戲程式碼；按音速計算距離延遲，並由延遲產生都卜勒效應；空氣吸收、衰減曲線和聲錐；針對耳機、經計算得到的雙耳渲染；線、面和路徑音源（河流、雨、閃電）；房間的早期反射，以及由物理射線得出的遮擋；雷聲根據每道閃電的通道合成（[doc/audio.md](doc/audio.md)）。
- **合成式空間音訊**：帶匯流排和效果器的混音器、同時發聲數限制、支援交叉淡入淡出的串流音樂、3D 定位聲音、遮擋和殘響區。範例的聲音都由程式碼計算。實測的演奏可以根據其立體聲頻譜離線重建（`src/audio/spectral.hpp`）（[doc/audio.md](doc/audio.md)）。
- **大型場景**：地形分塊，越遠越粗；成千上萬的植物或石頭以實例化方式繪製，遠處使用更簡單的形狀；在 Metal 上，還會只繪製每個視圖和每張陰影貼圖看得到的那些組（[doc/effects.md](doc/effects.md)）。
- **錄製**：任何程式都能把自己錄成 MP4，HEVC 畫面採用視窗自身的像素尺寸，並帶有最終混音（[doc/control.md](doc/control.md)）。
- **場景與資產**：實體、元件、變換層級、預製物件、關卡串流，以及一個內建 JSON 解析器的 glTF 2.0 讀取器（[doc/scene.md](doc/scene.md)、[doc/assets.md](doc/assets.md)）。
- **透過本機 socket 控制**：每個程式都可以用 `nvmen` 命令列工具驅動、查看狀態和截圖。測試正是這樣操作每一個範例和遊戲的（[doc/control.md](doc/control.md)）。

沒有一樣是借來的。Open Nvmen 只使用標準 C++20、平台內建的系統框架，以及為本專案編寫的程式碼。多媒體解碼由 nxmpeg 提供，它是本專案的配套框架，以 git 子模組的形式包含在內。所有範例都不存放網格、貼圖或聲音檔案：每個形狀、每張圖、每個聲音都在程式啟動時計算出來。

## 建置

Open Nvmen 只用 CMake 即可建置。需要 CMake 3.25 和支援 C++20 的編譯器，在 macOS 上還需要帶 Swift 5.9 或更高版本的 Xcode。macOS 是首個支援的平台；Windows 和 Linux 之後將遵循同一套介面。clone 時請加上 `--recursive`，或在既有的 clone 中執行 `git submodule update --init`，以確保 `submodules/nxmpeg` 存在。然後執行：

```
cmake --preset default
cmake --build --preset default
ctest --preset default
```

| 預設集 | 作用 |
|---|---|
| `cmake --preset default` | 在 `build/artifacts` 中設定 Xcode 建置 |
| `cmake --build --preset default` | 建置 Release 組態 |
| `cmake --build --preset debug` | 建置 Debug 組態 |
| `ctest --preset default` | 執行 Release 建置的全部單元測試、畫面測試和程式測試 |

範例和 `nvmen` 工具放在 `build/unsigned` 中（可用快取變數 `NVMEN_RUNNABLE_DIRECTORY` 更改位置）。Open Nvmen 也可以透過 `add_subdirectory` 在其他專案中建置。

程式測試會開啟真實的視窗。每個範例都會在 Metal 和 OpenGL 上分別啟動，並透過其控制 socket 進行驅動和檢查。

## 範例

每個範例都是即時執行的視窗程式：每一幀都重新模擬、重新繪製。預設使用 Metal 啟動，加上 `--graphics opengl` 則使用 OpenGL。下面的圖片是程式測試用 `nvmen screenshot` 截取的，左邊是 Metal，右邊是 OpenGL，兩個後端的場景都暫停在同一時刻；Resonance 的圖片在本頁頂部。

每個範例播放的聲音都在啟動時計算，沒有任何錄音。環境聲是無盡延續的，而不是循環播放：隨機片段在緩慢的隨機起伏中交叉淡入淡出，每種鳴叫都有 8 到 12 個變體。在 3D 範例（ocean、lake、mountains、volcano、alien-star、battle-station、machine-world 和 star-battle）中，按住左鍵拖曳可讓攝影機環繞其注視的目標，同時繼續沿原路徑前進。捲動或雙指捏合可縮放，點按右鍵重置視角。`nvmen view` 回報當前轉角，`nvmen view reset` 將其重置。聲音有自己的測試，均已通過。

| 範例 | Metal | OpenGL |
|---|---|---|
| **ocean**（`samples/ocean`，Ocean.app）：一支文藝復興時期的船隊（兩艘蓋倫帆船、一艘克拉克帆船和一艘卡拉維爾帆船，全部由程式碼打造）航行在多種尺度的風浪上。船隻隨湧浪俯仰、橫搖，海面有生成又消散的泡沫、粼粼日光、飄動的雲和移動的太陽<br>*聲音*：海浪和風；每艘船都帶著自己的船首破浪聲和船體吱嘎聲一同移動；攝影機上方有海鷗 | <img src="doc/screenshots/ocean-metal.png" width="400"> | <img src="doc/screenshots/ocean-opengl.png" width="400"> |
| **mountains**（`samples/mountains`，Mountains.app）：綿延 22 km 的雪山，太陽走過一整天，雲朵飄動，雲影隨之移動，還有薄霧，鏡頭緩緩飛過山谷<br>*聲音*：兩層風聲按高度混合，山脊上有陣風；接近地面時能聽到山谷溪流；遠處有猛禽的鳴叫 | <img src="doc/screenshots/mountains-metal.png" width="400"> | <img src="doc/screenshots/mountains-opengl.png" width="400"> |
| **lake**（`samples/lake`，Lake.app）：山間湖泊倒映著群峰和雲，水面有漣漪、陣風和打出圈圈波紋的陣雨，一艘繫泊的划艇隨水漂蕩<br>*聲音*：輕拍的湖水、鳥鳴和微風，永遠不會以同樣的方式重複兩次；陣雨經過時，計算生成的雨聲漸強，鳥兒安靜下來；小艇在水面上拍打、磕碰，聲音隨它漂移 | <img src="doc/screenshots/lake-metal.png" width="400"> | <img src="doc/screenshots/lake-opengl.png" width="400"> |
| **volcano**（`samples/volcano`，Volcano.app）：黃昏中的火山島。熔岩沿五條溝道流入大海，與海水相遇處蒸汽升騰。3,500 顆火花組成的噴泉、熔岩彈和 5,000 粒飄散的餘燼升入被照亮的火山灰柱，灰柱內部電光閃動，火山口和熔岩流上方熱浪扭曲，鏡頭緩慢環繞這一切<br>*聲音*：低沉的轟鳴和風聲；火山口熔岩翻泡，熔岩流沿途劈啪作響；雷聲從每道閃電的位置傳來，按 343 m/s 的音速隨距離延遲；火山口傳出噴發的爆響 | <img src="doc/screenshots/volcano-metal.png" width="400"> | <img src="doc/screenshots/volcano-opengl.png" width="400"> |
| **storm**（`samples/storm`，Storm.app）：一場雷暴掠過下雨的平原，聽者位於池塘岸邊。每次閃擊都從內部照亮雷雨雲；雷聲由那道閃電的通道生成，經過聲音傳播所需的時間後，先從閃電離聽者最近的一點傳來，再沿著閃電滾滾而過。它的測試已通過，會對照每道閃電檢查雷聲的延遲、方位和移動 | *截圖待補* | *截圖待補* |
| **particles**（`samples/particles`，Particles.app，開發中：可以執行，部分檢查仍未通過）：帶持久狀態的 GPU 粒子系統。砂輪火花從鋼牆上彈開，撞擊時濺出更小的火花；受光照並帶自陰影的煙霧和餘燼從火桶中升起；潰壩的水在水槽中歸於平靜，並繪製成有折射的液面；由 200,000 粒塵埃組成的沙塵暴隨風旋捲而過 | *截圖待補* | *截圖待補* |
| **alien-star**（`samples/alien-star`，AlienStar.app）：一顆表面脈動的橙色恆星，帶有日冕和七道電漿日珥；一顆帶條紋和光環的氣態巨行星及其岩質衛星；由十二部分組成的小行星帶；以及帶泛光和鏡頭光暈的星雲與星空<br>*聲音*：低沉的嗡鳴；靠近恆星時增強的電漿轟鳴；帶環巨行星移動時發出的低吟；寧靜的太空音樂 | <img src="doc/screenshots/alien-star-metal.png" width="400"> | <img src="doc/screenshots/alien-star-opengl.png" width="400"> |
| **battle-station**（`samples/battle-station`，BattleStation.app）：一座月球大小、外殼佈滿機械結構的空間站，有赤道溝槽、經線肋梁和數千個表面方塊，極冠上的透鏡、核心和電漿光束在充能時脈動。巡邏艦環繞著它飛行，背後是一顆帶大氣層的行星。攝影機俯衝進溝槽，沿一條肋梁疾馳，再翻越極點<br>*聲音*：太空低鳴；隨光束 30 秒充能過程升高的反應爐嘯叫；十艘巡邏艦的引擎聲；寧靜的太空音樂 | <img src="doc/screenshots/battle-station-metal.png" width="400"> | <img src="doc/screenshots/battle-station-opengl.png" width="400"> |
| **machine-world**（`samples/machine-world`，MachineWorld.app）：一顆由機械構成、包裹著大氣層的行星，兩分鐘自轉一晝夜。上面有塔樓林立的城市、發光的接縫、轉動的齒輪、滑動的板塊和活塞、管道和信標燈，還有一顆環繞它的衛星。飛行從軌道開始，下降到塔樓之間，再爬升離去，細節隨高度變化逐漸顯現<br>*聲音*：工廠般的嗡鳴隨高度上升而減弱，高空的氣流聲隨之增強；巨輪在原地碾磨；寧靜的太空音樂 | <img src="doc/screenshots/machine-world-metal.png" width="400"> | <img src="doc/screenshots/machine-world-opengl.png" width="400"> |
| **star-battle**（`samples/star-battle`，StarBattle.app）：兩支艦隊各有 16 架戰鬥機和帶護盾的主力艦，在一顆行星上空交戰。戰鬥機先編隊飛行，再按轉向行為追擊、規避和穿插，瞄準時計算提前量。能量彈用射線偵測判定命中，護盾在被擊中處泛起漣漪，戰鬥機炸成碎片後會再次出擊。鏡頭在追逐、過肩、環繞和主力艦視角之間切換<br>*聲音*：戰鬥機的射擊聲和砲塔的轟響從開火位置傳來；爆炸聲位於爆炸處；最近四架戰鬥機的引擎音高隨速度變化；主力艦低聲轟鳴；動作音樂 | <img src="doc/screenshots/star-battle-metal.png" width="400"> | <img src="doc/screenshots/star-battle-opengl.png" width="400"> |
| **collision**（`samples/collision`，Collision.app，開發中：可以執行，部分檢查仍未通過）：兩個旋渦星系彼此掠過，甩出潮汐尾和星橋，最終合併。它們的 150 萬顆恆星作為測試粒子在 GPU 上模擬，受彼此的暗暈、核球和星系盤作用。年老的黃色恆星和年輕的藍色恆星、粉色的恆星形成區、塵埃帶，以及帶泛光的 HDR 核球，襯著佈滿遙遠星系的星空。用滑鼠拖曳一個星系可以移動它，其中的恆星按動力學跟隨；在空白處拖曳可環繞視角，捲動可縮放，按 R 重新開始。它回應 `merger` 和 `audio` 指令<br>*聲音*：星系之下是低沉的嗡鳴和隆隆聲，另有一層帶音高的聲浪，音量和音高隨合併的潮汐應力上升，因此星系相互撕扯時聲音逐漸增強，殘餘星系趨於穩定時聲音隨之平復 | <img src="doc/screenshots/collision-metal.png" width="400"> | <img src="doc/screenshots/collision-opengl.png" width="400"> |
| **palace**（`samples/palace`，Palace.app）：光線追蹤的古羅馬中庭，有帶凹槽的科林斯柱、屋頂開口下水波蕩漾的雨水池、濕壁畫牆面、大理石地面、火光搖曳的青銅火盆，拱門外是柏樹。攝影機行走時，太陽劃過天空。用 `light mode` 可在光柵化、混合模式和路徑追蹤之間切換；圖片為混合模式<br>*聲音*：雨水池的水聲、花園裡的鳥鳴、劈啪作響的火盆、微風和一段平靜的主題音樂 | <img src="doc/screenshots/light-palace-hybrid-metal.png" width="400"> | <img src="doc/screenshots/light-palace-hybrid-opengl.png" width="400"> |
| **pharaoh**（`samples/pharaoh`，Pharaoh.app）：光線追蹤的古埃及神廟。室外，午後的斜陽中立著帶浮雕飾帶的塔門、巨像和方尖碑，還有搖曳的棕櫚和行走的人物。隨後攝影機上行進入多柱廳，裡面有紙莎草柱、星空天花板、蓮花池和鍍金王座，由油燈和屋頂縫隙射入的光柱照亮。圖片為光柵化模式下的神廟外景<br>*聲音*：沙漠的風、油燈、蓮花池，以及一段弗里吉亞屬調式的主題音樂 | <img src="doc/screenshots/pharaoh-metal.png" width="400"> | <img src="doc/screenshots/pharaoh-opengl.png" width="400"> |
| **resonance**（`samples/resonance`，Resonance.app）：以十一分鐘組曲呈現的空間音訊，專為耳機製作。聽者站在一座被水淹沒的圓形神廟廢墟中，四面都向天空敞開，周圍是八面巨鼓、懸掛的火焰燈、一圈火焰和樓廊上的合唱團；其間十四次離開神廟：走到北極光下，掠過黃昏的大海，穿過翠綠的清晨，沿著晨光溫暖的山脊，飛越沙漠，順著烽火山谷而下，掠過正午的海和月下的海，穿過秋日傍晚，經過初陽下的赤褐群峰，穿越海上風暴，進入黎明，掠過清晨的海，最後在日出的霞光中越過平靜的水面。風暴中，一個星系在神廟殘破的穹頂後方從天空墜落。開場文字和樂章標題由餘燼聚成，隨後又被吹散。八個樂章分別是 Fire（火）、Drums（鼓）、Beacons（烽火）、Oath（誓言）、Bells（鐘）、Storm（風暴）、Dawn（黎明）和 Grace（恩典），每個樂章都會推向高潮，並在下一樂章開始前結束。全曲只有兩段下雨，終段則歸於平靜：風暴已過，曙光泛起，合唱團把作品唱到終點。拖曳滑鼠轉頭時，聲音也隨之轉動。開場以羅馬大寫體顯示引擎的名字，提示戴上耳機，然後倒數計時。每次從頭執行都會錄製成 MP4，存入「下載」資料夾，採用視窗自身的像素尺寸並帶有聲音；`--record off` 可關閉錄製<br>*聲音*：全部為合成：鼓、鐘、合唱、法國號、弦樂、火、水、風和雷，透過延遲、都卜勒、頭部相關濾波和廳堂殘響置於空間之中 | <img src="doc/screenshots/resonance-temple.jpg" width="400"> | *尚未檢查* |
| **starfarer**（`samples/starfarer`，Starfarer.app）：一艘星際飛船一個多小時的航程，途經 73 個地點，從地球到仙女座星系再返回，由運動的鏡頭拍攝；詳見上文。可用 `voyage` 和 `rays` 命令控制<br>*聲音：* 即時合成的 60 軌管弦樂團，以及根據速度、距離和方向計算的引擎、岩石和雷聲 | <img src="doc/screenshots/starfarer-andromeda.jpg" width="400"> | <img src="doc/screenshots/starfarer-opengl.jpg" width="400"> |
| **jurassic**（`samples/jurassic`，Jurassic.app，新增：尚未觀看連續播放的效果）：日出時分的河流平原上，四種共十六隻恐龍，由十五個鏡頭拍成；詳見上文。可用 `valley` 指令控制<br>*聲音：*即時合成的 60 軌配樂、計算產生的動物叫聲、隨體重變化的腳步聲、螽斯和河水 | <img src="doc/screenshots/jurassic-herd.jpg" width="400"> | *截圖待補* |
| **soundscape**（`samples/soundscape`，Soundscape.app）：空間音訊。一個合成的持續音帶著都卜勒效應環繞聽者，經過牆後時被遮擋；在殘響區中，風鈴每四秒響一次，襯著計算生成的風聲和音樂匯流排上計算生成的主題音樂；音量表顯示每條匯流排。它回應 `audio` 和 `scene` 指令，其測試會檢查每條匯流排的音量表 | <img src="doc/screenshots/soundscape-metal.png" width="400"> | <img src="doc/screenshots/soundscape-opengl.png" width="400"> |
| **hello**（`samples/hello`，Hello.app）：最小的程式，一幅由兩個三角形組成的 2D 畫面<br>*聲音*：一段平靜的主題音樂和一聲鈴響 | <img src="doc/screenshots/hello-metal.png" width="400"> | <img src="doc/screenshots/hello-opengl.png" width="400"> |

### 光線追蹤

palace 和 pharaoh 範例用三種方式繪製同一場景，透過 `nvmen light mode` 選擇：raster（光柵化，只取首次命中，無陰影）、hybrid（混合模式，追蹤陰影、反射和一次反彈，經過降噪）和 path（完整的路徑追蹤，逐幀收斂）。

| | 光柵化 | 混合 | 路徑追蹤 |
|---|---|---|---|
| palace，Metal | <img src="doc/screenshots/light-palace-raster-metal.png" width="260"> | <img src="doc/screenshots/light-palace-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-palace-path-metal.png" width="260"> |
| palace，OpenGL | <img src="doc/screenshots/light-palace-raster-opengl.png" width="260"> | <img src="doc/screenshots/light-palace-hybrid-opengl.png" width="260"> | <img src="doc/screenshots/light-palace-path-opengl.png" width="260"> |
| pharaoh 大廳，Metal | <img src="doc/screenshots/light-pharaoh-hall-raster-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-hall-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-hall-path-metal.png" width="260"> |
| pharaoh 室外，Metal | <img src="doc/screenshots/pharaoh-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-outside-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-outside-path-metal.png" width="260"> |

每個視窗的左上角都會顯示幀率。`nvmen overlay off` 可將其隱藏，截圖中則從不出現。

以下是 60 Hz 螢幕上的即時幀率，由 `nvmen status` 讀取（`fps` 和 `gpu_ms`），測試機為一台同時還在執行其他任務的 Apple M4 Mac。Resonance 於 2026 年 12 月 24 日在 1250x703 點（2500x1406 像素）下測得，Starfarer 於 2026 年 12 月 29 日在 960x540 點（1920x1080 像素）下測得，當時另有兩個程式在使用同一塊圖形晶片，其餘於 2026 年 12 月 23 日在 1280x720 點下測得：

| 範例 | Metal | OpenGL |
|---|---|---|
| ocean | 60 fps，GPU 7.5 至 11.5 ms | 58 至 60 fps，GPU 11 至 13 ms |
| mountains | 60 fps，GPU 7 至 10 ms | 59 至 60 fps，GPU 10 至 11.5 ms |
| lake | 60 fps，GPU 3.5 至 13 ms | 60 fps，GPU 10.5 至 12.5 ms |
| hello | 60 fps，GPU 0.3 ms | 60 fps，GPU 0.2 ms |
| resonance，海面上 | 60 fps，GPU 14 至 15 ms | 未測量 |
| resonance，陸地上 | 26 至 47 fps，GPU 14 至 36 ms | 未測量 |
| resonance，神廟內 | 24 至 32 fps，GPU 26 至 49 ms | 未測量 |
| starfarer | 26 至 60 fps，GPU 14 至 40 ms | 未測量 |

## 遊戲

這些示範遊戲展示引擎在一個完整遊戲中能做到什麼：玩法、物理、特效和合成聲音融為一體。與範例一樣，它們顯示和播放的一切都由計算生成。

| 遊戲 | 操作 | Metal | OpenGL |
|---|---|---|---|
| <img src="games/saltmere/icon.svg" width="48" align="left"> **Saltmere**（`games/saltmere`，Saltmere.app，開發中：最新版本尚未執行過）：第三人稱海島遊戲。主角是一名徒步者（蒙皮角色，帶腳部反向運動學和物理角色控制器），在 700 m 的程式化島嶼上漫遊，要在日落前收集十個玻璃漁浮，並點亮山頂的烽火。島嶼四周是帶岸邊泡沫的風浪海面，太陽從午後移向黃昏，入夜後有星星，還有火焰、煙霧和餘燼粒子。海岸有帶貼圖的沙地、草皮和開裂、長滿地衣的岩石，點綴著草叢和海灘卵石；徒步者穿著有褶皺的防撕裂布料。所有聲音都由計算生成：最近海岸的浪聲，隨高度增強的風，白天的鳥和黃昏的蟋蟀，踩在沙、草、岩石或水上的腳步聲，玻璃的叮噹聲和自適應音樂。它回應 `game`、`game start` 以及 `game demo on` 或 `off` | W、A、S、D 移動；Shift 奔跑；空白鍵跳躍；Enter 開始；方向鍵轉動和俯仰攝影機；P 暫停。拖曳可環繞攝影機，捲動或雙指捏合可縮放 | <img src="doc/screenshots/saltmere-metal.png" width="300"> | <img src="doc/screenshots/saltmere-opengl.png" width="300"> |
| <img src="games/dustline/icon.svg" width="48" align="left"> **Dustline**（`games/dustline`，Dustline.app，開發中：可以執行，部分檢查仍未通過）：砂石路拉力賽段。駕駛一輛四輪驅動掀背車，在六分鐘倒數計時內繞舊石灰石採石場跑兩圈，車輛基於射線投射載具（懸吊、輪胎滑移、六速變速箱）。草捆、油桶、棧板和木柵欄都是由可斷裂關節連接的剛體，撞倒它們可以得分。塵土、飛濺的砂石、火花和木屑是 GPU 粒子。引擎聲、變速箱嘯叫、砂石聲和撞擊聲均為合成 | W 踩油門；S 煞車和倒車；A 和 D 轉向；空白鍵為手煞車；R 復位車輛；C 切換攝影機；Enter 開始；P 暫停。拖曳可環繞攝影機，捲動可縮放 | *截圖待補* | *截圖待補* |
| <img src="games/farlight/icon.svg" width="48" align="left"> **Farlight**（`games/farlight`，Farlight.app，開發中：可以執行，部分檢查仍未通過）：太空戰鬥。你要守衛海洋行星上空一座旋轉的環形空間站，抵御五波敵人，其中有突襲小艇（skiff）和發射飛彈的長矛機（lancer）。敵機的飛行由導航模組的轉向行為驅動；殘骸碎裂成剛體，在零重力中從環形站上彈開；爆炸由 GPU 火焰、煙霧和火花構成，每次爆炸帶一個點光源。所有聲音都是合成的，並置於空間之中。陰影為光柵化，不是光線追蹤 | 方向鍵控制俯仰和偏航；A 和 D 翻滾；W 和 S 調節油門；空白鍵發射機砲；X 發射飛彈；Z 選擇下一個目標；C 切換視角；Enter 開始；P 暫停。拖曳可環繞攝影機，捲動可縮放 | *截圖待補* | *截圖待補* |
| <img src="games/tidewick/icon.svg" width="48" align="left"> **Tidewick**（`games/tidewick`，Tidewick.app，開發中：可以執行，部分檢查仍未通過）：風雨之夜，一名點燈人穿行於被雨水浸透的港口小鎮，歷經五個夜晚：The Quay（碼頭）、The Slate Roofs（石板屋頂）、The Cannery（罐頭廠）、The Cliff Stair（懸崖階梯）和 The Lighthouse（燈塔）。他有滑翔外套、抓鉤繩和能照出隱藏之物的提燈。煤氣燈是檢查點，油瓶用來得分（每 100 個獎勵一條命），一路上有濱蟹、會躍起的水溝鰻、鐵製的潛水鐘步行者和燈蛾攔路，最後是 Boss Dredgemaw，要踩踏它卡住的爪子四次。所有美術、音樂和聲音都由程式碼計算；唯一的檔案是它的圖示。它的測試是 `nvmen.game.tidewick.metal` 和 `.opengl` | 方向鍵或 A 和 D 移動；空白鍵或 Z 跳躍，在空中按住可滑翔；Shift 奔跑；X 或 C 拋出抓鉤，上方向鍵或 W 收繩，下方向鍵或 S 放繩，跳躍則鬆開；P 或 Esc 暫停；Enter 確認；也可用手把搖桿移動。遊戲中點按左鍵朝游標方向拋出抓鉤，或鬆開抓鉤；選單中滑鼠停留為選取，點按為確定 | *截圖待補* | *截圖待補* |
| <img src="games/platformer/icon.svg" width="48" align="left"> **Sorrel**（`games/platformer`，Platformer.app，開發中：可以執行，部分檢查仍未通過）：一隻紅狐狸的回家之旅，共四關，穿過黃昏的森林、水晶洞穴、山間溪流和火把照亮的遺跡，盡頭有一頭野豬；有路線地圖、檢查點、結局和製作人員名單。所有畫面和聲音都由程式碼生成 | 左右方向鍵或 A 和 D 移動；Shift 或 X 奔跑；空白鍵、上方向鍵、W 或 Z 跳躍；Esc 或 P 暫停；R 重新開始。可用滑鼠點按標題、地圖、暫停和製作人員名單畫面上的按鈕 | *截圖待補* | *截圖待補* |

`games/` 下每增加一款新遊戲，都會在這裡列出操作方式和截圖。

## 從命令列驅動程式

每個用 Open Nvmen 建置的程式都會監聽一個以其工作階段命名的本機 Unix socket，`nvmen` 工具透過它與程式通訊。請求是一行文字，回應是一行 JSON。所有程式都回應 `status`、`screenshot`、`pixel`、`resize`、`key` 和 `quit`。場景程式還回應 `pause`、`resume`、`time`、`step`、`camera`、`sun` 和 `features`，畫布程式回應 `pause`、`resume`、`time` 和 `step`，光線追蹤範例回應 `light`。

```
build/unsigned/Ocean.app/Contents/MacOS/Ocean --session demo --graphics opengl &
build/unsigned/nvmen --session demo status
build/unsigned/nvmen --session demo pause
build/unsigned/nvmen --session demo screenshot ocean.png
build/unsigned/nvmen --session demo quit
```

程式接受 `--session NAME`、`--graphics metal|opengl`、`--size WIDTHxHEIGHT`、`--resolution points|retina` 和 `--render-scale full|adaptive`。指令、選項和回應的說明見 [doc/control.md](doc/control.md)。

## 目錄結構

```
CMakeLists.txt      建置定義（獨立建置或透過 add_subdirectory）
CMakePresets.json   設定、建置和測試的預設集
src/                引擎本體，每個模組一個資料夾
samples/            展示並測試引擎的小程式
games/              示範遊戲，各有自己的圖示
tests/              單元測試、畫面測試和程式測試
doc/                設計文件、指南和截圖
logos/              引擎標誌，單獨存放；羅馬碑刻大寫體的引擎名稱是另一個檔案
scripts/macos/      deploy.sh，為建置好的應用程式簽署並打包（cmake 目標 nvmen_sign 和 nvmen_deploy）
submodules/nxmpeg   音訊解碼所用的多媒體框架
```

## 文件（英文）

| 文件 | 內容 |
|---|---|
| [architecture.md](doc/architecture.md) | 整體設計：模組、相依性、規則、測試和建置順序 |
| [core.md](doc/core.md) | 記憶體、工作（job）、容器、名稱、數值、記錄、反射、序列化、檔案和時間 |
| [scene.md](doc/scene.md) | 實體、元件、變換、攝影機、光源、預製物件、串流和場景格式 |
| [render.md](doc/render.md) | 即時著色、貼圖、光源、光源網格和陰影 |
| [text.md](doc/text.md) | 向量字型：讀取輪廓、任意大小的文字、文字行 |
| [assets.md](doc/assets.md) | glTF 2.0 讀取器和網格預處理 |
| [animation.md](doc/animation.md) | 動畫片段、姿勢、混合、狀態機、反向運動學和蒙皮 |
| [physics.md](doc/physics.md) | 剛體、碰撞、關節、查詢、觸發器、角色、布娃娃和載具 |
| [navigation.md](doc/navigation.md) | 轉向、導航網格、路徑查詢、群眾、方格搜尋和決策 |
| [light.md](doc/light.md) | 光線追蹤、路徑追蹤、降噪器，以及 palace 和 pharaoh 範例 |
| [effects.md](doc/effects.md) | 由配方計算的自然現象、文字、樹木和粒子系統 |
| [audio.md](doc/audio.md) | 混音器、聲音、音樂、空間與雙耳聲音、殘響，以及 Resonance 的樂譜 |
| [control.md](doc/control.md) | 工作階段、控制 socket、全部指令、錄製和 `nvmen` 工具 |

## 授權條款

MIT。見 [LICENSE](LICENSE)。
