<p align="center"><b>デモ動画：</b> <a href="https://youtu.be/LwQSCOnUaLA">https://youtu.be/LwQSCOnUaLA</a></p>

<p align="center"><a href="README.md">English</a> | <a href="README.fr.md">Français</a> | <a href="README.zh-Hans.md">简体中文</a> | <a href="README.zh-Hant.md">繁體中文</a> | <b>日本語</b> | <a href="README.ko.md">한국어</a></p>

<p align="center"><img src="logos/01.svg" alt="Open Nvmen" width="200"></p>

# Open Nvmen 聖霊エンジン

Open Nvmen（聖霊エンジン）は、2Dおよび3Dゲーム向けの汎用オープンソースエンジンです。C++20でゼロから書かれており、macOSではSwift製のホストを使います。

## デモと、そのテスト内容

上の動画は、エンジン全体を対象とした初めての長時間テスト、**Resonance**（`samples/resonance`）です。撮影したのはエンジン自身で、Apple M4搭載MacのMetal上でリアルタイムに実行しながら、2500 x 1406ピクセルで録画しました。フレームレートは、分ごとに見て毎秒22〜48フレームです。**ヘッドホンを着用してください**。音が全方位を動き回ります。動画には、冒頭から最後の一音まで、11分半の全編が収められています。

舞台は、水に浸かったローマ神殿の廃墟です。8つの巨大な太鼓に囲まれて立ち、そこから14回、外の世界へ出ていきます。ロゴとシステム標準の書体を除き、画像、モデル、音のいずれもファイルからは読み込みません。すべてが計算で作られています。

| テスト対象 | 見どころ・聴きどころ |
|---|---|
| **空間オーディオ** | 太鼓、合唱、炎、雷鳴がそれぞれリスナーの周囲に位置を持ち、距離に応じて遅れて届き、通り過ぎるときに音高が変わり、頭の向きによって聞こえ方が変わる。炎は神殿をぐるりと囲むように次々と燃え移り、その音も一緒に回っていく |
| **コードによる音楽** | 完結した8つの楽章からなる、譜面に書かれた楽曲。約12,000のキューを、合成した太鼓、鐘、合唱、ホルン、弦楽器で鳴らし、リアルタイムでミックスする |
| **水** | 神殿の水面は太鼓、炎、空を映し、雨、しずく、太鼓の一打がそこに波を立てる。外海は夕暮れ、真昼、月夜、嵐、夜明けの姿を見せる |
| **空と光** | 夜から真昼までの太陽、月、雲、2度の夜明け、そして高度95〜330 kmで折り重なり漂うオーロラ |
| **地形** | 22 kmにわたる夜明けの光の山々、砂漠、草原。遠くほど簡略化され、4カスケードの太陽シャドウが落ちる |
| **森** | 種から枝を1本ずつ伸ばして育てた8種類の木。高さ、幅、傾き、樹齢はさまざまで、朝は緑、秋は金色に染まる |
| **炎、嵐、宇宙** | 炎、雨、稲妻、そして流星とともに空から落ちてくる銀河 |
| **パーティクル** | 言葉やタイトルが火の粉から集まって形になり、燃えて吹き散らされる |
| **録画** | エンジンが再生しながら、映像と音声を合わせてMP4に自分で書き出す |

| | |
|---|---|
| <img src="doc/screenshots/resonance-temple.jpg" width="400" alt="太鼓と炎のある神殿"> | <img src="doc/screenshots/resonance-northern-lights.jpg" width="400" alt="夜の峰々にかかるオーロラ"> |
| <img src="doc/screenshots/resonance-forest.jpg" width="400" alt="緑の朝の森"> | <img src="doc/screenshots/resonance-autumn.jpg" width="400" alt="秋を迎えた同じ谷"> |
| <img src="doc/screenshots/resonance-falling-galaxy.jpg" width="400" alt="雨の神殿に降る銀河と流星"> | <img src="doc/screenshots/resonance-storm.jpg" width="400" alt="荒れた海に走る稲妻"> |
| <img src="doc/screenshots/resonance-moonlit-sea.jpg" width="400" alt="月明かりの海"> | <img src="doc/screenshots/resonance-dawn.jpg" width="400" alt="山々の夜明け"> |

検証の状況は次のとおりです。`nvmen.sample.resonance.sound`は、オーディオデバイスを使わずに全曲をレンダリングし、ラウドネス、すべての楽章が完結していること、音が頭の向きに追従することをチェックします。映像はMetal上で目視により評価しました。OpenGLではまだ確認しておらず、プログラムテストの`nvmen.sample.resonance.metal`と`.opengl`もまだ実行していません。デモを再生するには、エンジンをビルドして`build/unsigned/Resonance.app`を開いてください。

## Starfarer：星々をめぐる1時間

**Starfarer**（`samples/starfarer`）は、1隻の宇宙船が実在する73の場所をめぐる、1時間あまりの旅を描きます。地球を出発し、8つの惑星すべてをめぐり、小惑星帯、カイパーベルト、オールトの雲を抜けて、ほかの恒星、星雲、ブラックホール、天の川銀河の中心、ほかの銀河へと進み、最後は故郷に戻って新しい夜明けを迎えます。場所ごとに、その名前が画面に表示され、航海日誌が飛行した日数、年数、光年数を伝えます。宇宙船と航海日誌はフィクションです。景色は映画として構成したもので、実際の縮尺ではありません。

- **カメラ**は映画のように動きます。遠くの光の点から始まり、船体の上を飛び越え、雲や環をかすめ、船のまわりを回り、後ろに離れて振り返ります。
- **宇宙船**はMetalでレイトレーシングされます。磨かれた外板に、船自身、惑星、恒星、銀河が映り込みます。`nvmen rays off`でレイトレーシングなしの表示と比べられます。
- **音楽**『The Long Light』は、60トラックのオーケストラが演奏します。どの楽器も演奏と同時に合成され、聴く人のまわりの空間にそれぞれの席があります。
- **効果音**は動きから計算されます。エンジン、岩、雷鳴は速度、距離、方向に応じて変わり、通り過ぎるときに音の高さが滑らかに変化します。実際の宇宙は無音ですが、これは映画です。

| | |
|---|---|
| <img src="doc/screenshots/starfarer-earth.jpg" width="400" alt="地球の上を飛ぶ宇宙船"> | <img src="doc/screenshots/starfarer-asteroids.jpg" width="400" alt="小惑星帯を抜けて"> |
| <img src="doc/screenshots/starfarer-saturn.jpg" width="400" alt="土星とその環"> | <img src="doc/screenshots/starfarer-orion.jpg" width="400" alt="オリオン大星雲をかすめて"> |
| <img src="doc/screenshots/starfarer-black-hole.jpg" width="400" alt="ブラックホールの縁"> | <img src="doc/screenshots/starfarer-galactic-centre.jpg" width="400" alt="天の川銀河の中心"> |
| <img src="doc/screenshots/starfarer-andromeda.jpg" width="400" alt="アンドロメダ銀河"> | <img src="doc/screenshots/starfarer-dawn.jpg" width="400" alt="新しい夜明け"> |

裏付けとなるテスト：`nvmen.sample.starfarer.metal`と`.opengl`はプログラムを実行し、8か所で止めて、画面、音楽の同期、カメラの動きを確認します。`nvmen.sample.starfarer.sound`は音声デバイスを使わずに音楽をレンダリングして測定します。これらのテストは合格しています。1時間全体を耳で評価した人はまだいません。OpenGLではレイトレーシングを使いません。再生するには、エンジンをビルドして`build/unsigned/Starfarer.app`を開いてください。

## Jurassic：1億5千万年前の夜明け

**Jurassic**（`samples/jurassic`、新規：画像は1枚ずつ確認済みだが、動いている様子はまだ誰も見ていない）は、3分半の自然映像です。実際に同じ時代、同じ土地に生きていた4種の恐竜、ブラキオサウルス、ステゴサウルス、ドリオサウルス、アロサウルスが、針葉樹、木生シダ、ソテツ類、トクサの茂る川辺の平原を行き交います。ダウンロードしたモデルや録音は一切使っていません。

- **動物**はすべてコードから作られます。骨、筋肉、うろこのある皮膚、歯、骨板まで計算し、歩くときは一歩ごとに足を地面に着けます。大きさは化石に基づいています。
- **鳴き声**も計算で作ります。キリギリスの仲間の声は、化石の翅から知られているものです。鳥の声はありません。当時、鳥はまだほとんどいませんでした。
- **音楽**『First Light』はこの映像のために書かれ、Starfarerと同じ60トラックのオーケストラがその場で演奏します。狩る者が吠える瞬間、音楽は静まります。

| | |
|---|---|
| <img src="doc/screenshots/jurassic-dawn.jpg" width="400" alt="夜明けの川にかかる霧"> | <img src="doc/screenshots/jurassic-brachiosaurus.jpg" width="400" alt="下から見上げたブラキオサウルス"> |
| <img src="doc/screenshots/jurassic-stegosaurus.jpg" width="400" alt="ステゴサウルスと骨板"> | <img src="doc/screenshots/jurassic-herd.jpg" width="400" alt="水辺のドリオサウルス"> |
| <img src="doc/screenshots/jurassic-eye.jpg" width="400" alt="アロサウルスの目"> | <img src="doc/screenshots/jurassic-roar.jpg" width="400" alt="吠える狩人"> |
| <img src="doc/screenshots/jurassic-flight.jpg" width="400" alt="川沿いに逃げる群れ"> | <img src="doc/screenshots/jurassic-morning.jpg" width="400" alt="朝へ歩む巨獣たち"> |

裏付けとなるテスト：`nvmen.sample.jurassic.valley`は、動物の大きさ、着いた足が滑らないこと、動物どうしがすり抜けないこと、カメラの経路、鳴き声、音楽を確認し、合格しています。画面を確認する`nvmen.sample.jurassic.metal`と`.opengl`はまだ実行していません。再生するには、エンジンをビルドして`build/unsigned/Jurassic.app`を開いてください。

## エンジンの機能

1つのコードベースに、次の機能がすべて入っています。

- **2つのグラフィックスバックエンド**：共通のインターフェースの下にMetalとOpenGL 4.1を備える。さらにCPUトレーサーがあり、GPUが描いた画像はすべてこれと照合する。
- **リアルタイムレンダリング**：テクスチャ付きサーフェスの物理ベースシェーディング（アルベド、法線、ORM、エミッシブの各マップ。sRGBを正しく扱うミップマップと異方性フィルタリングに対応し、ImageIOで読み込むか、12種類のマテリアルについてはコードで計算する）、ベイクした空によるイメージベースドライティング、クラスター化したライトグリッドで扱う黒体放射色のポイント、スポット、矩形、ディスクライト、PCSSによる柔らかい半影を持つ4カスケードの太陽シャドウ、ローカルライト用のスポットシャドウとキューブシャドウ。内容はMetalとOpenGLで同一（[doc/render.md](doc/render.md)）。
- **ライトトレーシング**：ラスター、ハイブリッド（シャドウ、反射、屈折、1バウンスの間接光をトレース）、完全なパストレーシングの3方式。独自のBVH（Bounding Volume Hierarchy）、GPUが対応していればMetalのハードウェアレイトレーシング、そして時空間デノイザーを使う。どの3Dシーンでも、MetalとOpenGLの両方で、`scene.tracing`または`light`コマンドから有効にできる。得られるのは、太陽やランプの柔らかい影、アンビエントオクルージョン、ライトプローブのキャッシュを使った1バウンスの間接光、反射で、いずれも通常のフレーム内でデノイズされる。シーン全体をパストレーシングで描くこともできる。`nvmen.light.tracing`は、トレースしたシャドウ、オクルージョン、カラーブリーディング、反射をCPUのリファレンスと照合し、GPUテストは両バックエンドをそのリファレンスと比較する。直近の実行では、CPUとOpenGLのテストは合格し、Metalのテストでは2つのチェックが失敗した（[doc/light.md](doc/light.md)）。
- **プロシージャルな世界とエフェクト**：地形、風波、水、雲、大気、宇宙のシーン。溶岩、パーティクル、ボリューム、稲妻、陽炎、銀河の合体も小さなレシピから計算する。オーロラ、落ちてくる銀河、炎、水面に波紋を広げる雨、種から育つ8種類の木、火の粉から集まって形になる言葉もある（[doc/effects.md](doc/effects.md)）。
- **パーティクルシステム**：GPUによる生成と再利用、フォースフィールド（アトラクター、渦、カールノイズ、風ボリューム、抗力）、寿命に応じた色、サイズ、回転の変化、消滅時と衝突時のサブエミッター、平面、球、ボックス、距離場、シーン深度との衝突、深度ソートされセルフシャドウを持つライティング対応のソフトな煙、モーションブラー付きの火花、スクリーンスペースで液面を描くPosition Based Fluids、N体重力、フロッキング。MetalとOpenGLに対応。
- **物理**：接触、摩擦、スリープを扱う剛体。任意の凸形状を組み合わせた複合形状。制限、駆動、摩擦を持つコーンツイストジョイントと6軸ジョイント。壊れたときの力を報告する破壊可能なジョイント。アニメーションスケルトンから作られ、脱力することもアニメーションに追従することもできるラグドール。レイ、シェイプキャスト、オーバーラップの各クエリ、トリガー、カプセル型のキャラクター。ジョブシステム上でのアイランドの並列求解（シングルスレッド時とビット単位で一致）と、剛体、接触、ジョイントのデバッグ描画用ライン（[doc/physics.md](doc/physics.md)）。
- **ソフトボディ**：自己衝突、風、空気抵抗を扱うXPBDのクロス、ロープ、四面体で構成したゼリー状のボリューム。ピン留めとアタッチメントは剛体と双方向に連成する（[doc/physics.md](doc/physics.md)）。
- **2D物理**：円、カプセル、角丸ポリゴン。破壊可能な回転、直動、溶接、距離、マウスの各ジョイント。スリープ、センサー、レイキャストとシェイプキャスト。斜面、段差、足場、物を押す動作に対応した2Dキャラクター（[doc/physics.md](doc/physics.md)）。
- **車両**：スプリングとダンパーのサスペンションを持つレイキャスト式ホイール、アンチロールバー、スリップと摩擦円を扱うマジックフォーミュラのタイヤ、ブレーキとハンドブレーキ、エンジンのトルクカーブ、オートマチックトランスミッション。
- **アニメーション**：スケルトン、クリップ、ブレンドとレイヤー、ステートマシン、インバースキネマティクス、スキニング（[doc/animation.md](doc/animation.md)）。
- **ナビゲーション**：ステアリング行動。三角形とハイトフィールドから構築するナビメッシュ（ボクセル化し、傾斜、段差、頭上の高さでフィルタリングし、エージェントの半径で収縮させ、単調領域を経て凸ポリゴンにする）。タイル化されており、障害物の周囲は実行時にタイル単位で再構築する。ジャンプ、はしご、ドア用のオフメッシュリンク。メッシュ上の経路クエリとして、エリアコスト付きA*、オフメッシュリンクを通るファンネル経路、レイキャスト、最近傍点、壁沿いのスライド移動。経路コリドー、RVO（Reciprocal Velocity Obstacle）による回避、分離、オフメッシュのジャンプ、はしご、ドアに対応したエージェントの群衆。A*、ジャンプポイント探索、見通し判定、平滑化、フローフィールドによるグリッド経路探索と、ウェイポイントグラフ（[doc/navigation.md](doc/navigation.md)）。
- **AI**：ビヘイビアツリー（メモリ型とリアクティブ型のシーケンスとセレクター、並列ノード、デコレーター、ブラックボード）、応答曲線を使うユーティリティ選択、ステートマシン。いずれもJSONから読み込める（[doc/navigation.md](doc/navigation.md)）。
- **空間の中の音**：ボイスは、ゲーム側のコードなしでノード、エンティティ、ライト、パーティクルエミッター、カメラに追従する。音速に基づく距離遅延とその遅延から生じるドップラー効果、空気吸収、減衰カーブとコーン。計算によるヘッドホン向けバイノーラルレンダリング。線、面、経路の音源（川、雨、稲妻）。部屋の初期反射と、物理レイによるオクルージョン。稲妻ごとの放電路から合成する雷鳴（[doc/audio.md](doc/audio.md)）。
- **合成による空間オーディオ**：バスとエフェクトを備えたミキサー、ボイス数の制限、クロスフェード付きの音楽ストリーミング、3D定位、オクルージョン、リバーブゾーン。サンプルの音はコードで計算している。実測した演奏は、そのステレオスペクトルからオフラインで再構築できる（`src/audio/spectral.hpp`）（[doc/audio.md](doc/audio.md)）。
- **大規模シーン**：遠くほど粗くなるタイル分割の地形と、インスタンス描画による数千の植物や石。遠方ではより単純な形状を使い、Metalでは各ビューと各シャドウマップから見えるグループだけを描画する（[doc/effects.md](doc/effects.md)）。
- **録画**：どのプログラムも自分自身をMP4に録画できる。映像はウィンドウの実ピクセル数のHEVCで、最終ミックスの音声が付く（[doc/control.md](doc/control.md)）。
- **シーンとアセット**：エンティティ、コンポーネント、トランスフォーム階層、プレハブ、レベルストリーミング、独自のJSONリーダーを使うglTF 2.0リーダー（[doc/scene.md](doc/scene.md)、[doc/assets.md](doc/assets.md)）。
- **ローカルソケットによる制御**：すべてのプログラムは、コマンドラインツール`nvmen`から操作、状態の確認、スクリーンショットの取得ができる。テストもこの仕組みで全サンプルと全ゲームを動かしている（[doc/control.md](doc/control.md)）。

借り物は一切ありません。Open Nvmenが使うのは、標準のC++20、プラットフォーム自身のシステムフレームワーク、そしてこのプロジェクトのために書かれたコードだけです。マルチメディアのデコードは、gitサブモジュールとして含まれる姉妹フレームワークのnxmpegが担います。メッシュ、テクスチャ、音声のファイルを持つサンプルは1つもありません。形状も画像も音も、すべてプログラムの起動時に計算されます。

## ビルド

Open NvmenはCMakeだけでビルドできます。必要なのはCMake 3.25とC++20コンパイラで、macOSではさらにXcodeとSwift 5.9以降が必要です。最初の対応プラットフォームはmacOSで、WindowsとLinuxも同じインターフェースで続く予定です。`submodules/nxmpeg`が揃うように、`--recursive`を付けてクローンするか、既存のクローンで`git submodule update --init`を実行してください。その後、次のコマンドを実行します。

```
cmake --preset default
cmake --build --preset default
ctest --preset default
```

| プリセット | 動作 |
|---|---|
| `cmake --preset default` | `build/artifacts`にXcodeビルドを構成する |
| `cmake --build --preset default` | Release構成をビルドする |
| `cmake --build --preset debug` | Debug構成をビルドする |
| `ctest --preset default` | Releaseビルドのユニットテスト、画像テスト、プログラムテストをすべて実行する |

サンプルと`nvmen`ツールは`build/unsigned`に出力されます（出力先はキャッシュ変数`NVMEN_RUNNABLE_DIRECTORY`で変更できます）。`add_subdirectory`を使えば、Open Nvmenを別のプロジェクトの中でビルドすることもできます。

プログラムテストは実際のウィンドウを開きます。各サンプルを起動し、制御ソケット経由で操作とチェックを行います。これをMetalとOpenGLの両方で実施します。

## サンプル

サンプルはどれもリアルタイムで動くウィンドウプログラムで、フレームごとにシミュレーションと描画をやり直します。既定ではMetalで起動し、`--graphics opengl`を付けるとOpenGLで起動します。以下の画像は、プログラムテストが`nvmen screenshot`で撮影したものです。左がMetal、右がOpenGLで、両バックエンドとも同じ瞬間で一時停止したシーンです。Resonanceの画像はこのページの上部にあります。

どのサンプルも、起動時に計算した音を鳴らします。録音された音は一切ありません。環境音はループではなく、途切れなく続きます。ランダムなテイクがクロスフェードし、そこにゆっくりとしたランダムな強弱のうねりが加わります。鳴き声にはそれぞれ8〜12種類のバリエーションがあります。3Dサンプル（ocean、lake、mountains、volcano、alien-star、battle-station、machine-world、star-battle）では、左ボタンのドラッグで、カメラが経路をたどり続けたまま注視点の周りを回ります。スクロールまたはピンチでズームし、右クリックで視点をリセットします。`nvmen view`は現在の回転量を表示し、`nvmen view reset`はそれをリセットします。音には専用のテストがあり、合格しています。

| サンプル | Metal | OpenGL |
|---|---|---|
| **ocean**（`samples/ocean`、Ocean.app）：ルネサンス期の船団（ガレオン船2隻、キャラック船1隻、キャラベル船1隻、すべてコードで造形）が、大小さまざまなスケールの風波の上を進む。船はうねりに合わせて縦横に揺れ、海には生まれては消える泡、太陽のきらめき、流れる雲、動く太陽が見える<br>*サウンド*：波と風。船ごとに、船とともに動く船首の波音と船体のきしみ。カメラの上空にはカモメ | <img src="doc/screenshots/ocean-metal.png" width="400"> | <img src="doc/screenshots/ocean-opengl.png" width="400"> |
| **mountains**（`samples/mountains`、Mountains.app）：昼の太陽に照らされた、22 kmにわたる山脈の雪の峰々。流れる雲とその動く影、霞があり、カメラは谷間をゆっくりと飛ぶ<br>*サウンド*：高度に応じてブレンドする2層の風と、尾根の突風。地表近くでは谷川のせせらぎ。遠くに猛禽の鳴き声 | <img src="doc/screenshots/mountains-metal.png" width="400"> | <img src="doc/screenshots/mountains-opengl.png" width="400"> |
| **lake**（`samples/lake`、Lake.app）：峰々と雲を映す山の湖。さざ波、突風、水面に波紋を広げるにわか雨、係留されたまま漂う手漕ぎボート<br>*サウンド*：二度と同じ繰り返しにならない、岸に寄せる水音、鳥のさえずり、そよ風。にわか雨が通ると計算された雨音が高まり、鳥は静かになる。ボートは水に当たってぴしゃり、ごとりと音を立て、その音は漂うボートについていく | <img src="doc/screenshots/lake-metal.png" width="400"> | <img src="doc/screenshots/lake-opengl.png" width="400"> |
| **volcano**（`samples/volcano`、Volcano.app）：夕暮れの火山島。溶岩が5本の流路を下って海に入り、水に触れて蒸気を上げる。3,500個の火花の噴泉、火山弾、漂う5,000個の火の粉が、光を受けた噴煙の中へ昇り、噴煙の中では稲妻が光り、火口と溶岩流の上には陽炎が揺らめく。全体をゆっくりと周回するカメラで見せる<br>*サウンド*：低い地鳴りと風。火口で泡立ち、流れに沿ってぱちぱちとはぜる溶岩。雷鳴はそれぞれの稲妻の位置から、343 m/sで距離の分だけ遅れて届く。火口からは噴火の爆発音 | <img src="doc/screenshots/volcano-metal.png" width="400"> | <img src="doc/screenshots/volcano-opengl.png" width="400"> |
| **storm**（`samples/storm`、Storm.app）：雨の平原を横切る雷雨を、池のほとりで聴く。落雷のたびに雷雲が内側から照らされる。その稲妻の放電路から作られた雷鳴は、稲妻の最も近い点から、音が届くのにかかる時間だけ遅れて到達し、そこから稲妻に沿って轟いていく。テストは合格しており、雷鳴の遅延、左右の方向、動きを稲妻ごとに照合する | *スクリーンショットは準備中* | *スクリーンショットは準備中* |
| **particles**（`samples/particles`、Particles.app、開発中：動作するが、一部のチェックはまだ失敗する）：状態を保持し続けるGPUパーティクルシステム。グラインダーの火花は鋼の壁で跳ね返り、当たるとさらに小さな火花を散らす。火を焚いたドラム缶からは、ライティングとセルフシャドウの付いた煙と火の粉が立ち昇る。ダム崩壊の水は水槽に落ち着き、屈折する液面として描かれる。200,000粒の砂塵嵐が風に乗って渦巻きながら通り過ぎる | *スクリーンショットは準備中* | *スクリーンショットは準備中* |
| **alien-star**（`samples/alien-star`、AlienStar.app）：脈動する表面、コロナ、7つのプラズマのプロミネンスを持つオレンジ色の恒星。岩石の衛星を従えた、縞模様と環のある巨大ガス惑星。12の部分からなる小惑星帯。ブルームとレンズフレアの付いた星雲と星空<br>*サウンド*：低いドローン音。恒星に近づくほど大きくなるプラズマの轟音。動きながらうなる、環のある巨大惑星。静かな宇宙の音楽 | <img src="doc/screenshots/alien-star-metal.png" width="400"> | <img src="doc/screenshots/alien-star-opengl.png" width="400"> |
| **battle-station**（`samples/battle-station`、BattleStation.app）：機械で覆われた、月ほどの大きさの宇宙ステーション。赤道の溝、経線に沿ったリブ、数千の表面ブロックを備え、極にある冠状の構造では、レンズ、コア、プラズマビームがチャージに合わせて脈動する。大気を持つ惑星を背に、哨戒艦がその周りを回る。カメラは溝に飛び込み、リブに沿って進み、極を越えて上昇する<br>*サウンド*：宇宙のハム音。ビームの30秒のチャージとともに高まるリアクターのうなり。10隻の哨戒艦のエンジン音。静かな宇宙の音楽 | <img src="doc/screenshots/battle-station-metal.png" width="400"> | <img src="doc/screenshots/battle-station-opengl.png" width="400"> |
| **machine-world**（`samples/machine-world`、MachineWorld.app）：大気に包まれた機械仕掛けの惑星が、2分間の1日で自転する。塔の立ち並ぶ都市、光る継ぎ目、回る歯車、スライドするプレートとピストン、パイプと標識灯、周回する月がある。飛行は軌道上から始まり、塔の間へ降下し、再び上昇して抜けていく。高度に応じて細部が現れる<br>*サウンド*：高度が上がると薄れ、代わって上空の大気の音が増していく、工場のようなハム音。その場で軋みながら回る巨大な歯車。静かな宇宙の音楽 | <img src="doc/screenshots/machine-world-metal.png" width="400"> | <img src="doc/screenshots/machine-world-opengl.png" width="400"> |
| **star-battle**（`samples/star-battle`、StarBattle.app）：それぞれ16機の戦闘機とシールドを備えた主力艦からなる2つの艦隊が、惑星の上空で戦う。戦闘機は編隊で飛び、続いてステアリング行動で追跡、回避、蛇行し、偏差射撃で狙う。光弾の命中はレイテストで判定し、シールドは被弾した箇所が波打ち、戦闘機は爆発して破片になり、再び発進する。カメラは追尾、肩越し、周回、主力艦の各ショットを切り替える<br>*サウンド*：発射位置から鳴る戦闘機の射撃音と砲塔の轟音。爆発の位置で鳴る爆発音。最も近い4機のエンジン音は速度に応じて音高が変わる。主力艦のハム音。アクション音楽 | <img src="doc/screenshots/star-battle-metal.png" width="400"> | <img src="doc/screenshots/star-battle-opengl.png" width="400"> |
| **collision**（`samples/collision`、Collision.app、開発中：動作するが、一部のチェックはまだ失敗する）：2つの渦巻銀河がすれ違い、潮汐尾と潮汐の橋を伸ばして合体する。150万個の星は、互いのハロー、バルジ、ディスクの中を動くテスト粒子としてGPUでシミュレートする。古い黄色の星と若い青い星、ピンク色の星形成領域、ダストレーン、ブルームの付いたHDRのバルジが、遠方の銀河からなる星空を背に浮かぶ。マウスで銀河をドラッグすると銀河が動き、その星々は力学に従ってついてくる。何もない場所のドラッグで周回、スクロールでズーム、Rで最初からやり直す。`merger`と`audio`に応答する<br>*サウンド*：銀河の下で響く低いドローン音と地鳴り。そこに、合体の潮汐応力とともに音量と音高が上がる、音程のある第2のうねりが重なる。銀河が互いを引き裂くにつれて音は高まり、残骸が落ち着くにつれて静まる | <img src="doc/screenshots/collision-metal.png" width="400"> | <img src="doc/screenshots/collision-opengl.png" width="400"> |
| **palace**（`samples/palace`、Palace.app）：ライトトレーシングで描くローマのアトリウム。縦溝の入ったコリント式の円柱、屋根の開口部の下で波立つインプルウィウム、フレスコ画の壁、大理石の床、炎の揺れる青銅の火鉢、アーチの向こうの糸杉。カメラが歩く間に太陽が空を横切る。`light mode`でラスター、ハイブリッド、パストレーシングを切り替える。画像はハイブリッド<br>*サウンド*：インプルウィウムの水音、庭の鳥、ぱちぱちとはぜる火鉢、そよ風、穏やかなテーマ曲 | <img src="doc/screenshots/light-palace-hybrid-metal.png" width="400"> | <img src="doc/screenshots/light-palace-hybrid-opengl.png" width="400"> |
| **pharaoh**（`samples/pharaoh`、Pharaoh.app）：ライトトレーシングで描くエジプトの神殿。屋外では、午後遅くの光の中に、浮き彫りの帯装飾が施された塔門、巨像、オベリスク、揺れるヤシの木、歩く人々が見える。続いてカメラは上昇して多柱室へ入る。パピルス柱、星の天井、蓮池、金箔の玉座があり、ランプと、屋根の隙間から差し込む陽光に照らされている。画像はラスターモードの神殿の外観<br>*サウンド*：砂漠の風、オイルランプ、蓮池、フリジアン・ドミナント旋法のテーマ曲 | <img src="doc/screenshots/pharaoh-metal.png" width="400"> | <img src="doc/screenshots/pharaoh-opengl.png" width="400"> |
| **resonance**（`samples/resonance`、Resonance.app）：11分間の組曲として仕立てた、ヘッドホン向けの空間オーディオ。リスナーは、四方が空に開けた、水に浸かった円形神殿の廃墟に立つ。周囲には8つの巨大な太鼓、吊り下げられた炎のランプ、炎の輪、回廊の合唱隊がある。そこから14回、外へ出ていく。オーロラの下、夕暮れの海の上、緑の朝、夜明けの光に染まる暖かな尾根沿い、砂漠の上、烽火の並ぶ谷、真昼の海と月明かりの海の上、秋の夕べ、朝日を受けた赤褐色の峰々、海の嵐、夜明けの中、朝の海の上、そして最後に、日の出の輝きに包まれた静かな水面。嵐の中では、神殿の壊れたドームの向こうで銀河が空から落ちてくる。冒頭の言葉と楽章のタイトルは、火の粉から集まって形になり、また吹き散らされる。8つの楽章、Fire（炎）、Drums（太鼓）、Beacons（烽火）、Oath（誓い）、Bells（鐘）、Storm（嵐）、Dawn（夜明け）、Grace（恩寵）は、それぞれクライマックスへと高まり、次が始まる前に終わる。雨が降るのは2つの場面だけで、最後の場面は穏やかだ。嵐は去り、夜明けが輝き、合唱が曲を終わりまで歌い上げる。ドラッグで頭の向きを変えると、音も一緒に回る。冒頭ではエンジンの名前をローマン体の大文字で示し、ヘッドホンの着用を促し、カウントダウンする。最初から再生するたびに、ウィンドウの実ピクセル数で音声付きのMP4として「ダウンロード」フォルダに録画する。`--record off`で無効にできる<br>*サウンド*：太鼓、鐘、合唱、ホルン、弦楽器、炎、水、風、雷鳴のすべてを合成し、遅延、ドップラー効果、頭部伝達フィルタリング、ホールの響きで空間に配置する | <img src="doc/screenshots/resonance-temple.jpg" width="400"> | *未確認* |
| **starfarer**（`samples/starfarer`、Starfarer.app）：宇宙船が73の場所をめぐる1時間あまりの旅。地球からアンドロメダ銀河まで行って戻る道のりを、動くカメラで撮影します。詳しくは上で説明しています。`voyage`と`rays`のコマンドに応答します<br>*音：* その場で合成される60トラックのオーケストラと、速度、距離、方向から計算されるエンジン、岩、雷鳴 | <img src="doc/screenshots/starfarer-andromeda.jpg" width="400"> | <img src="doc/screenshots/starfarer-opengl.jpg" width="400"> |
| **jurassic**（`samples/jurassic`、Jurassic.app、新規：動いている様子は未確認）：夜明けの川辺の平原を行く4種16頭の恐竜を、15のショットで撮った映像。詳しくは上記。`valley`コマンドに応答する<br>*サウンド：*その場で合成する60トラックの音楽、計算で作る動物の声、体重に応じた足音、キリギリスの仲間、川の音 | <img src="doc/screenshots/jurassic-herd.jpg" width="400"> | *スクリーンショットは準備中* |
| **soundscape**（`samples/soundscape`、Soundscape.app）：空間オーディオ。合成したドローン音がドップラー効果を伴ってリスナーの周りを回り、壁の後ろを通るときに遮蔽される。計算された風の環境音と、音楽バスで流れる計算されたテーマ曲の上で、チャイムが4秒ごとに鳴る。全体がリバーブゾーンの中にあり、メーターが各バスを表示する。`audio`と`scene`に応答し、テストは全バスのメーターをチェックする | <img src="doc/screenshots/soundscape-metal.png" width="400"> | <img src="doc/screenshots/soundscape-opengl.png" width="400"> |
| **hello**（`samples/hello`、Hello.app）：最小のプログラム。2つの三角形からなる2D画像<br>*サウンド*：穏やかなテーマ曲とチャイム | <img src="doc/screenshots/hello-metal.png" width="400"> | <img src="doc/screenshots/hello-opengl.png" width="400"> |

### ライトトレーシング

palaceとpharaohのサンプルは、同じシーンを3つの方式で描画します。方式は`nvmen light mode`で選びます。ラスター（最初のヒットのみ、シャドウなし）、ハイブリッド（シャドウ、反射、1バウンスをトレースしてデノイズ）、パス（完全なパストレーシング、フレームを重ねて収束）の3つです。

| | ラスター | ハイブリッド | パス |
|---|---|---|---|
| palace、Metal | <img src="doc/screenshots/light-palace-raster-metal.png" width="260"> | <img src="doc/screenshots/light-palace-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-palace-path-metal.png" width="260"> |
| palace、OpenGL | <img src="doc/screenshots/light-palace-raster-opengl.png" width="260"> | <img src="doc/screenshots/light-palace-hybrid-opengl.png" width="260"> | <img src="doc/screenshots/light-palace-path-opengl.png" width="260"> |
| pharaohの多柱室、Metal | <img src="doc/screenshots/light-pharaoh-hall-raster-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-hall-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-hall-path-metal.png" width="260"> |
| pharaohの屋外、Metal | <img src="doc/screenshots/pharaoh-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-outside-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-outside-path-metal.png" width="260"> |

各ウィンドウの左上隅にはフレームレートが表示されます。`nvmen overlay off`で非表示にできます。スクリーンショットに写ることはありません。

次の表は、60 Hzのディスプレイでのリアルタイム実行時のフレームレートです。ほかの作業と共用しているApple M4搭載Macで、`nvmen status`（`fps`と`gpu_ms`）から読み取りました。Resonanceは2026年12月24日に1250x703ポイント（2500x1406ピクセル）で、Starfarerは2026年12月29日に960x540ポイント（1920x1080ピクセル）で（ほかの2つのプログラムが同じグラフィックスチップで描画中）、それ以外は2026年12月23日に1280x720ポイントで計測しています。

| サンプル | Metal | OpenGL |
|---|---|---|
| ocean | 60 fps、GPU 7.5〜11.5 ms | 58〜60 fps、GPU 11〜13 ms |
| mountains | 60 fps、GPU 7〜10 ms | 59〜60 fps、GPU 10〜11.5 ms |
| lake | 60 fps、GPU 3.5〜13 ms | 60 fps、GPU 10.5〜12.5 ms |
| hello | 60 fps、GPU 0.3 ms | 60 fps、GPU 0.2 ms |
| resonance、海の上 | 60 fps、GPU 14〜15 ms | 未計測 |
| resonance、陸の上 | 26〜47 fps、GPU 14〜36 ms | 未計測 |
| resonance、神殿の中 | 24〜32 fps、GPU 26〜49 ms | 未計測 |
| starfarer | 26〜60 fps、GPU 14〜40 ms | 未計測 |

## ゲーム

デモゲームは、ゲームプレイ、物理、エフェクト、合成サウンドを組み合わせ、1本のゲーム全体でエンジンに何ができるかを示します。サンプルと同じく、画面に映るものも鳴る音もすべて計算で作られます。

| ゲーム | 操作 | Metal | OpenGL |
|---|---|---|---|
| <img src="games/saltmere/icon.svg" width="48" align="left"> **Saltmere**（`games/saltmere`、Saltmere.app、開発中：最新版はまだ実行していない）：三人称視点の島のゲーム。足のインバースキネマティクスと物理ベースのキャラクターコントローラーを備えたスキンメッシュのハイカーが、700 mのプロシージャルな島を歩き回り、日没までにガラスの漁業用浮き玉を10個集めて山頂の灯火台に火をともす。島には、岸辺に泡の立つ風波の海、午後から夕暮れへと動く太陽と日没後の星、炎と煙と火の粉のパーティクルがある。海岸はテクスチャ付きの砂、芝、ひび割れて地衣類に覆われた岩で、草むらと浜の小石が散らばり、ハイカーはしわの寄ったリップストップ生地の服を着ている。音はすべて計算によるもので、最も近い岸の波音、高度とともに強まる風、昼の鳥と夕暮れのコオロギ、砂、草、岩、水を踏む足音、ガラスの触れ合う音、状況に応じて変わる音楽がある。`game`、`game start`、`game demo on`または`off`に応答する | W、A、S、Dで移動、Shiftで走る、スペースでジャンプ、Returnで開始、矢印キーでカメラの旋回と上下、Pで一時停止。ドラッグでカメラが周回し、スクロールまたはピンチでズーム | <img src="doc/screenshots/saltmere-metal.png" width="300"> | <img src="doc/screenshots/saltmere-opengl.png" width="300"> |
| <img src="games/dustline/icon.svg" width="48" align="left"> **Dustline**（`games/dustline`、Dustline.app、開発中：動作するが、一部のチェックはまだ失敗する）：グラベルラリーのステージ。古い石灰岩の採石場を、6分の制限時間内に2周する。乗るのは、レイキャスト式の車両（サスペンション、タイヤスリップ、6速ギアボックス）で動く四輪駆動のハッチバック。わら束、ドラム缶、パレット、木の柵は破壊可能なジョイントでつないだ剛体で、なぎ倒すと得点になる。土煙、跳ね上がる砂利、火花、木片はGPUパーティクル。エンジン音、ギアボックスのうなり、砂利の音、衝突音は合成 | Wでアクセル、Sでブレーキと後退、AとDでステアリング、スペースでハンドブレーキ、Rで車を復帰、Cでカメラ切り替え、Returnで開始、Pで一時停止。ドラッグでカメラが周回し、スクロールでズーム | *スクリーンショットは準備中* | *スクリーンショットは準備中* |
| <img src="games/farlight/icon.svg" width="48" align="left"> **Farlight**（`games/farlight`、Farlight.app、開発中：動作するが、一部のチェックはまだ失敗する）：宇宙戦闘。海洋惑星の上空で回転するリング型ステーションを、襲撃者の小型艇スキフと、ミサイルを撃つランサーによる5波の攻撃から守る。襲撃者はナビゲーションのステアリングで飛ぶ。残骸は剛体に砕け、無重力の中でリングに当たって跳ね返る。爆発はGPUによる炎、煙、火花で、それぞれにポイントライトが1つ付く。音はすべて合成し、空間に配置している。シャドウはレイトレーシングではなくラスター | 矢印キーでピッチとヨー、AとDでロール、WとSでスロットル調整、スペースで機関砲、Xでミサイル、Zで次の標的を選択、Cで視点切り替え、Returnで開始、Pで一時停止。ドラッグでカメラが周回し、スクロールでズーム | *スクリーンショットは準備中* | *スクリーンショットは準備中* |
| <img src="games/tidewick/icon.svg" width="48" align="left"> **Tidewick**（`games/tidewick`、Tidewick.app、開発中：動作するが、一部のチェックはまだ失敗する）：嵐の夜、点灯夫が雨に濡れた港町を渡っていく。全5夜で、The Quay（埠頭）、The Slate Roofs（スレート屋根）、The Cannery（缶詰工場）、The Cliff Stair（崖の階段）、The Lighthouse（灯台）と続く。装備は滑空用のコート、グラップル用のロープ、隠れたものを照らし出すランタン。ガス灯はチェックポイントになり、油の小瓶は得点になる（100個ごとに残機が1つ増える）。磯のカニ、飛び跳ねる排水路のウナギ、鉄の潜水鐘型ウォーカー、灯に集まる蛾が行く手を阻む。最後に待つボスDredgemawは、はまって抜けなくなったハサミを4回踏みつけて倒す。アート、音楽、音はすべてコードで計算し、ファイルはアイコンだけ。テストは`nvmen.game.tidewick.metal`と`.opengl` | 矢印キーまたはAとDで移動、スペースまたはZでジャンプ、空中で押し続けると滑空、Shiftで走る、XまたはCでグラップルを投げる、上またはWでロープを縮め、下またはSで伸ばし、ジャンプで離す、PまたはEscで一時停止、Returnで決定。ゲームパッドのスティックでも移動できる。プレイ中は左クリックでポインターの方向へグラップルを投げるか、ロープを離す。メニューではポインターを重ねて選択し、クリックで決定する | *スクリーンショットは準備中* | *スクリーンショットは準備中* |
| <img src="games/platformer/icon.svg" width="48" align="left"> **Sorrel**（`games/platformer`、Platformer.app、開発中：動作するが、一部のチェックはまだ失敗する）：赤いキツネが家路をたどる全4レベルの旅。夕暮れの森、水晶の洞窟、山の渓流、そして最後にイノシシが待つ、松明に照らされた遺跡を抜けていく。道のりを示すマップ、チェックポイント、エンディング、クレジットを備える。絵も音もすべてコードで作られている | 左右またはAとDで移動、ShiftまたはXで走る、スペース、上、W、Zのいずれかでジャンプ、EscまたはPで一時停止、Rでやり直し。タイトル、マップ、一時停止、クレジットの各画面のボタンはマウスでクリックする | *スクリーンショットは準備中* | *スクリーンショットは準備中* |

`games/`以下に新しいゲームが加わるたびに、操作方法とスクリーンショットを添えてここに掲載します。

## コマンドラインからプログラムを操作する

Open Nvmenで作られたプログラムはすべて、セッション名の付いたローカルのUnixソケットで待ち受け、`nvmen`ツールがそこに接続します。リクエストは1行のテキスト、応答は1行のJSONです。すべてのプログラムが`status`、`screenshot`、`pixel`、`resize`、`key`、`quit`に応答します。シーンはさらに`pause`、`resume`、`time`、`step`、`camera`、`sun`、`features`に、キャンバスは`pause`、`resume`、`time`、`step`に、ライトトレーシングのサンプルは`light`に応答します。

```
build/unsigned/Ocean.app/Contents/MacOS/Ocean --session demo --graphics opengl &
build/unsigned/nvmen --session demo status
build/unsigned/nvmen --session demo pause
build/unsigned/nvmen --session demo screenshot ocean.png
build/unsigned/nvmen --session demo quit
```

プログラムには`--session NAME`、`--graphics metal|opengl`、`--size WIDTHxHEIGHT`、`--resolution points|retina`、`--render-scale full|adaptive`を指定できます。コマンド、オプション、応答の詳細は[doc/control.md](doc/control.md)に記載しています。

## ディレクトリ構成

```
CMakeLists.txt      ビルド定義（単体またはadd_subdirectory）
CMakePresets.json   構成、ビルド、テストのプリセット
src/                エンジン本体（モジュールごとに1フォルダ）
samples/            エンジンの機能を示し、テストする小さなプログラム
games/              デモゲーム（それぞれ専用のアイコン付き）
tests/              ユニットテスト、画像テスト、プログラムテスト
doc/                設計、ガイド、スクリーンショット
logos/              エンジンのロゴ単体。碑文風のローマン体大文字で刻んだ名前は別ファイル
scripts/macos/      deploy.sh：ビルド済みアプリの署名とパッケージ化（cmakeターゲットはnvmen_signとnvmen_deploy）
submodules/nxmpeg   オーディオのデコードに使うマルチメディアフレームワーク
```

## ドキュメント（英語）

| ドキュメント | 内容 |
|---|---|
| [architecture.md](doc/architecture.md) | 設計：モジュール、依存関係、規則、テスト、ビルド順序 |
| [core.md](doc/core.md) | メモリ、ジョブ、コンテナ、名前、数値、ログ、リフレクション、シリアライズ、ファイル、時間 |
| [scene.md](doc/scene.md) | エンティティ、コンポーネント、トランスフォーム、カメラ、ライト、プレハブ、ストリーミング、シーンフォーマット |
| [render.md](doc/render.md) | リアルタイムシェーディング、テクスチャ、ライト、ライトグリッド、シャドウ |
| [text.md](doc/text.md) | ベクターフォント：アウトラインの読み込み、任意のサイズの文字、テキスト行 |
| [assets.md](doc/assets.md) | glTF 2.0リーダーとメッシュの前処理 |
| [animation.md](doc/animation.md) | クリップ、ポーズ、ブレンド、ステートマシン、インバースキネマティクス、スキニング |
| [physics.md](doc/physics.md) | 剛体、衝突、ジョイント、クエリ、トリガー、キャラクター、ラグドール、車両 |
| [navigation.md](doc/navigation.md) | ステアリング、ナビメッシュ、経路クエリ、群衆、グリッド探索、意思決定 |
| [light.md](doc/light.md) | レイトレーシング、パストレーシング、デノイザー、palaceとpharaohのサンプル |
| [effects.md](doc/effects.md) | レシピから計算する自然現象、文字、木、パーティクルシステム |
| [audio.md](doc/audio.md) | ミキサー、サウンド、音楽、空間オーディオとバイノーラル、リバーブ、Resonanceの楽譜 |
| [control.md](doc/control.md) | セッション、制御ソケット、全コマンド、録画、`nvmen`ツール |

## ライセンス

MITライセンスです。[LICENSE](LICENSE)を参照してください。
