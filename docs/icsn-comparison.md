# CCN-Liteと独自ICSNセンサノードの実装比較

## 比較対象と根拠

| 対象 | 参照版と範囲 |
|---|---|
| CCN-Lite上流 | [`e3182a3a79ebf9cda59d81d8cf11a05f0455261d`][ccnl]。Cのコア、NDN-TLV、UNIXのI/Oを参照。 |
| ESP32向けCCN-Lite | 基点 `9d3f1c2b985e68d6ef5051ea7769899b006d8a41` は実機確認済みの単体版。比較対象の2台版は調査時点の作業ツリー。固定MACの `consumer`・`producer` を対象とする。 |
| 独自ICSNセンサノード | [`be1dd32a17b8a654620b8c41132ff9e789214a21`][icsn] のコミット済みソース。ローカルチェックアウトでは変更前後が混ざらないよう `git show HEAD:<path>` で参照した。 |
| 外部接続の補足 | 同系統のESP32ブリッジ [`d88031cc8e7a40387b525e21d0fb428735331e2f`][bridge] とRaspberry Piゲートウェイ [`2d9c5c27710eeb8f614ebc533ef3dcde2f18bc8c`][gateway] は、別リポジトリのコミット済みソースを参照。 |

未コミットの2台版を特定する主要ファイルの Git blob ID は `platformio.ini` が `91c26b0fdccdba9d131a8a2cf896c79ab9e9c578`、`scripts/build_ccnl.py` が `fed1ac75e40bf27dfac3120362a381cf82aa0741`、`src/ccnl/espnow_relay.c` が `e0e20d16c6e5669647e21c90f07c474ee1c06483`、`src/espnow_transport.cpp` が `47e41a45d8dde6a7f007fb86e89134a3ebe82e00`、`src/network_main.cpp` が `3f3ef6389ee8cc09108b82ce37cdbfa6857be0b2`。以降の「2台版」はこの作業ツリーを指す。ESP32単体版のCSヒットは実機確認済みで、2台版はビルド確認済み。以下の性能への影響は、特記したパケット長を除き仮説である。 [2台版の構成と検証範囲](espnow.md)

## 設計思想とモジュールの対応

両実装はコンテンツ名で要求し、キャッシュまたは要求が通った経路を使ってDataを返す。ESP32版はともにPlatformIO・ArduinoとESP-NOWを使える。CCN-Liteは複数環境とワイヤ形式で使える軽量ICNリレーをCで提供し、今回のESP32移植ではNDN-TLVだけを構成に入れる。独自ICSNはESP32センサ網のユースケースをC++の境界とリポジトリに分離し、ノードプロファイル、設定、診断、ピア認証まで運用機能を備える。 [CCN-Liteビルド構成][ccnl-cmake] · [ICSN README][icsn-readme] · [ICSNの組み立て][icsn-main]

| 責務 | CCN-Lite上流／ESP32移植 | 独自ICSNセンサノード |
|---|---|---|
| 起動・アプリ | `src/network_main.cpp` の `setup()`・`loop()`、`src/ccnl/espnow_relay.c` の `ccnl_espnow_relay_init()`。ConsumerとProducerは別ビルド。 | `src/main.cpp` の `setup()`・`loop()`・`readSensorData()`。グローバルなリポジトリを `UseCaseInteractor` に注入し、同じノードでデータ投入・応答・転送を行う。 [ICSNの起動とコマンド][icsn-main] |
| I/Oとface | `src/espnow_transport.cpp` の `begin()`・`send()`・`on_receive()`、C側の `link_tx()`。受信コールバックはキューにコピーし、Arduinoタスクだけがリレーを操作する。 | `ESP-NOWController.cpp` の `initializeCommunication()`・`registerPeerIfNeeded()`・`sendPacketToAddresses()`。`onDataReceive()` から `processReceivedPacket()` を直接呼び、ユースケースと必要な送信まで進める。センサ登録やCLIは `loop()` 側にもあるため、実行コンテキストとテーブルへの同時アクセス条件を測定時に記録する。 [CCN-Liteの無線アダプタ](../src/espnow_transport.cpp) · [ICSNコントローラ][icsn-controller] · [ICSNのコールバック][icsn-main] |
| パケット処理・転送 | `ccnl-dispatch.c` の `ccnl_core_RX()`、`ccnl-pkt-ndntlv.c`、`ccnl-fwd.c` の `ccnl_fwd_handleInterest()`・`ccnl_fwd_handleContent()`、`ccnl-relay.c`。 | `CommunicationData` ↔ `InputData`・`OutputData` の変換は `receiveMessage()`。判断は `IInputBoundary` を実装する `UseCaseInteractor::handleInterestReceive()`・`handleDataReceive()`。 [ディスパッチ][ccnl-dispatch] · [NDNコーデック][ccnl-ndn] · [転送][ccnl-fwd] · [ICSNコントローラ][icsn-controller] · [ICSNユースケース][icsn-use] |
| 状態と構成 | `struct ccnl_relay_s` にface・FIB・PIT・CSと容量を保持し、CのAPIで操作する。ローカル受信には `ccnl_app_RX()` を使う。 | `IForwardingInformationBase`、`IPendingInterestTable`、`IContentStore`、`IRIB` の各実装。`generate_node_profile.py` でビルド時容量と実行時設定を生成する。 [リレー構造体][ccnl-relay-h] · [ICSNインターフェース][icsn-interfaces] · [プロファイル生成][icsn-generator] |

## FIB・PIT・CS・RIB・faceの実装

| 対象 | CCN-Lite | 独自ICSN |
|---|---|---|
| FIB | リスト。`ccnl_fib_add_entry()` は同じsuite・同じプレフィックスのfaceを更新する。`ccnl_interest_propagate()` は各エントリを走査し、プレフィックスが一致する候補すべてに転送し得る。入力faceへの折り返し条件も適用する。2台版ではConsumerの `/esp32/demo` を1件設定する。 | `LRUForwardingInformationBase::fibLpmLookup()` は名前の深さに応じた2段階の最長プレフィックス探索。仮想プレフィックスの `maximumDepth` を使って深い候補を探索する。選択した実エントリは複数ネクストホップを保持できる。`find()` と `get()` で探索が2回走り、`get()` は要求された名前でも `cache.put()` を行う。 [上流のFIBと転送][ccnl-relay] · [ICSNのFIB][icsn-fib] |
| PIT | `ccnl_interest_new()`・`ccnl_interest_isSame()`・`ccnl_interest_append_pending()`。名前・suite・対応セレクタで照合し、要求元faceをまとめ、新規エントリで転送する。上限超過は新規作成を拒否する。Data照合またはageingで削除する。 | `LRUPendingInterestTable::save()` は完全一致の名前へ要求元MACをマージする。`handleInterestReceive()` は既存PITの有無で転送を抑制せず、CSミスごとにFIBを検索する。FIBミス時にも先にPIT保存を試みる。`handleDataReceive()` の完全一致で削除し、センサノードに周期的なPIT満了処理は確認できない。 [上流のPIT][ccnl-interest] · [上流のInterest処理][ccnl-fwd] · [ICSNのPIT][icsn-pit] · [ICSNユースケース][icsn-use] |
| CS | 解析したパケットとワイヤバッファを保持するリスト。`ccnl_ndntlv_cMatch()` と `ccnl_i_prefixof_c()` で名前・セレクタを照合する。`ccnl_content_add2cache()` は同名を重複扱いし、満杯時は非静的エントリから最も古い `last_used` を探す。InterestのCSヒット時に `last_used` を更新する処理は確認できない。`ccnl_do_ageing()` は非静的Dataの古さとFreshnessを扱う。2台版はProducerに静的1件、Consumerの挿入を無効にする。 | `LRUContentStore` は名前の完全一致で、ハッシュ側にペイロードスロット番号を持つ。`save()` は新スロットとペイロードを確保してから既存スロットを解放する。ネットワークDataはPIT照合後に登録し、ローカルセンサデータも登録できる。参照コミットのセンサCSにTTL判定は確認できない。 [上流のCS][ccnl-relay] · [NDN照合][ccnl-ndn] · [名前照合][ccnl-prefix] · [ICSNのCS][icsn-cs] · [ICSNユースケース][icsn-use] |
| RIB | 比較対象のESP32構成はアプリからFIBを直接構成する。独立したRIBや経路配布は使わない。 | `PrefixTreeRIB::addRoute()` が起動時の `fib_init` を受けてFIBへ実・仮想エントリを反映する。クラス名にTreeを含むが、内部は名前をキーとする `std::unordered_map`。配布プロトコルとは別の制御プレーン内の経路台帳である。 [ESP32リレー](../src/ccnl/espnow_relay.c) · [RIBの型][icsn-rib-h] · [RIBの更新][icsn-rib] · [ICSNの設定適用][icsn-controller] |
| face相当 | `ccnl_get_face_or_create()` がインターフェース番号・リンク層アドレスを対応付ける。ローカルfaceは `ifndx=-1`。固定ピアは静的faceで、一般の動的faceはageing対象。 | 次ホップと要求元はMACを表す文字列で保持し、送信時にバイト列へ変換する。リンク上の状態はESP-NOWのピア登録と、別のピア別カウンタ表が担う。 `sendInterest()` には宛先MACを直接渡す。 [上流のface][ccnl-relay] · [ESP32リレー](../src/ccnl/espnow_relay.c) · [ICSNコントローラ][icsn-controller] · [ピアカウンタ][icsn-counter] |

### 検索コストと満杯時の実際の挙動

- CCN-LiteのFIB・PIT・CSは候補数に概ね比例して走査が増え、1候補あたりの名前比較はコンポーネント数や一致長に依存する。PITの要求元やFIBの一致faceが増えれば追加の処理と送信が発生する。FIBには2台版固有の登録件数1という設定があり、上流のリストそのものの容量を意味しない。CSの追加判定は満杯時の退避と `<=` の境界条件を含むため、静的エントリ混在時は設定上限と実際の占有数を分けて記録する。 [上流のリレー][ccnl-relay] · [上流のPIT][ccnl-interest]
- ICSNの `FixedSizeLRUCache` は固定エントリ配列、2倍のハッシュスロット、線形プロービング、添字で表す双方向リストを持つ。短いプローブでは名前長に応じたハッシュ計算が中心となる。衝突、名前の深さ、FIBの候補プレフィックス生成・再探索が増えると処理コストも増える。新規登録時の空きエントリ探索は線形で、現行 `put()` は満杯で新規キーを拒否する。LRU順を持つ点と自動退避の有無は別である。CSはペイロードの空きスロットが先に必要なので、全スロット占有時は同じ名前の更新も失敗し得る。さらに、`remove()` がプローブ列途中のスロットを空に戻し、`findHashSlot()` が空スロットで検索を止めるため、削除後の衝突キーの到達性は検証対象とする。 [固定サイズLRU][icsn-lru] · [ICSNのFIB][icsn-fib] · [ICSNのCS][icsn-cs]
- ICSNの `sensor` プロファイルはFIB/PIT/CS/RIBが16/8/8/16、`cluster_head` は64/32/48/80。FIB次ホップ・PIT要求元・RIB次ホップの上限は各4または8。仮想FIBエントリと検索結果のキーも物理FIB枠を消費するため、登録経路数と物理枠数を併記する。2台版CCN-LiteはPIT 1件、Producerの静的CS 1件、ConsumerはCS挿入無効。 [センサプロファイル][icsn-sensor] · [クラスタヘッドプロファイル][icsn-cluster] · [ESP32リレー](../src/ccnl/espnow_relay.c)

### メモリ管理

CCN-Liteは `ccnl_malloc`・`ccnl_calloc`・`ccnl_free` を通してface、PIT、待機face、プレフィックス、パケットを必要時に確保・解放する。解析済みパケットがワイヤバッファを持ち、送信にもバッファを使う。容量が小さい2台版でも、上流汎用分岐のリレーにインターフェース配列とキュー領域が含まれる。パケット生成の作業領域は上流の `CCNL_MAX_PACKET_SIZE`（この分岐では8,096 B）で確保され、ESP-NOWの送信上限250 Bと独立している。Wi-Fi受信キュー4枠も別に確保する。 [上流の割当ラッパー][ccnl-malloc] · [ビルド定数][ccnl-defs] · [パケット生成][ccnl-builder] · [ESP-NOWアダプタ](../src/espnow_transport.cpp)

ICSNは固定配列にテーブル枠、キャッシュの添字、識別子集合、ピアカウンタを用意する。長さに応じて動的に確保される `std::string`・`std::set`、RIBの `std::unordered_map`、別領域のCSペイロード、HMAC計算時のコンテキストも使う。CSペイロードはプロファイルとボードが対応すればPSRAM優先・ヒープへのフォールバックで確保する。WROOM-32Eでの評価は内部RAMを揃え、PSRAM有無による効果は別条件で測る。 [固定サイズLRU][icsn-lru] · [RIB型][icsn-rib-h] · [CSペイロード管理][icsn-cs] · [プロファイル生成][icsn-generator] · [ピアカウンタ][icsn-counter]

## Interest/Data、経路・再送、ワイヤ形式

**CCN-Liteの2台版。** Consumerで `ccnl_espnow_relay_interest()` がInterestを生成し、ローカルfaceで `ccnl_core_RX()` に投入する。上流がCS、PIT、FIBの順に辿り、Producerは静的CSヒットで入力faceへ返す。ConsumerはPITを照合し、`ccnl_app_RX()` でペイロードを受け、充足したPITを削除する。`ccnl_do_ageing()` は1秒周期で呼ばれ、未解決Interestの再送と期限切れを扱う。設定Lifetimeは3000 msで、上流の汎用経路は秒単位で判定する。 [ESP32リレー](../src/ccnl/espnow_relay.c) · [Arduino側のageing](../src/network_main.cpp) · [上流の転送][ccnl-fwd] · [上流のageing][ccnl-relay]

**ICSNセンサノード。** `sendInterest()` が初回要求を指定MACへ直接送る。受信側で `processReceivedPacket()` が長さ・種別・構成に応じた認証を処理し、`handleInterestReceive()` がホップ値のしきい値を確認してCS照合、PIT保存、FIB検索へ進む。FIBミスは破棄。CSヒットはホップ値0のDataを要求元へ返す。DataはPITに一致するとPITを消してキャッシュし、要求元へ送る。未一致のDataは転送しない。単発送信コマンド経由の初回Interestはセンサノード自身のPITを作らないため、末端での成功は有効Dataの受信・照合点を別途観測する。Tickerの定期要求はアプリの新規送信であり、参照コミットにPIT単位の自動再送は見当たらない。`readSensorData()` → `sendSensorData()` → `receiveSensorData()` はサンプル値 `26.5C` のローカルCS投入である。 [ICSNの起動とCLI][icsn-main] · [送受信][icsn-controller] · [ICSNユースケース][icsn-use]

CCN-Lite上流の `ccnl_pkt_fwdOK()` はNDN-TLVのScopeを転送可否の条件に使う。2台版のInterest生成ではScopeを含めず、ICSNのような転送ごとに増加するホップ値は載せない。上流の `USE_RONR` は、FIBに一致するfaceがないときの探索送信などを有効にするが、2台版では有効にしていない。複数ホップの比較では実測ホップ数と各実装の転送制限を記録する。 [上流の転送可否][ccnl-fwd] · [上流の転送ループ][ccnl-relay] · [NDN生成][ccnl-builder] · [ESP32のビルドフラグ](../scripts/build_ccnl.py)

| ワイヤ上の観点 | CCN-Liteの2台版 | 独自ICSN |
|---|---|---|
| 構造 | 可変長のNDN-TLV。Interestにコンポーネント化したName・Nonce・InterestLifetime、DataにName・MetaInfo・Content・署名欄。NDN-TLVをESP-NOWのデータ部にそのまま載せる。 | packed `CommunicationData` の固定167 B（10+1+100+20+4+32）。種別文字列・ホップ値・名前・内容・counter・HMAC。転送先MACの配列はアプリ側の `ESP_NOWControlData` にあり、167 Bに含まれない。名前・内容の通常の上限は終端を除いて99 B・19 B。 |
| 計測例 | `/esp32/demo` と16 Bの内容では単体実機ログがInterest 27 B、Data 44 B。2台版の3000 ms Lifetimeも27 Bになる設計。 | 同名・同内容が収まる場合もInterest/Data各167 B。片道1フレームずつのアプリデータ量はCCN-Liteの例で71 B、ICSN形式で334 B。空中のMACヘッダ・ACK・無線再試行・複数転送は別集計。 |

[NDNエンコーダ][ccnl-ndn] · [単体実機結果](porting.md#検証結果) · [2台版の生成](../src/ccnl/demo_packets.c) · [ICSNワイヤ構造][icsn-wire] · [ICSN送信処理][icsn-controller]

## セキュリティ、移植性、外部接続

- **セキュリティ。** CCN-Liteの2台版は送信元MACと長さ・外側の型を照合する。今回の構成にはESP-NOW暗号化、`USE_HMAC256`、`USE_DUP_CHECK` がなく、既定Data生成の `SignatureValue` は空。Nonceの存在と送信元認証は個別の機能である。ICSNはESP-NOWのPMK/LMKと、ICSNのHMAC-SHA256・ピア別counterを別々に設定できる。受信時はHMACを検証して次のcounter値との厳密一致を求める。欠落・順序変化・片側再起動の影響は成功率の別条件とする。`sendPacketToAddresses()` は `buildPacketForAddress(..., true, ...)` を呼ぶため、受信側設定でHMAC検証を無効にしても、その設定だけで送信HMACを省略できるとは言えない。鍵・ピア表の条件も記録する。 [ESP-NOWアダプタ](../src/espnow_transport.cpp) · [ビルドフラグ](../scripts/build_ccnl.py) · [上流Data生成][ccnl-ndn] · [ICSNコントローラ][icsn-controller] · [ピアカウンタ][icsn-counter]
- **通信依存と拡張性。** CCN-Liteは `ccnl_core_RX()` と `ccnl_ll_TX_ptr` を境界にでき、上流UNIX版はUDP等のI/Oを持つ。今回のアダプタは固定ピアのみを受け付け、無線側も送信完了待ちを1件とする。ICSNはリポジトリのインターフェースで検索・蓄積の実装を交換できる。I/Oを移植する場合は `ESP_NOWController` にあるMAC識別、固定ワイヤ構造、Wi-Fiコールバック、ピア認証を新しい境界に接続する。 [上流UNIX I/O][ccnl-unix] · [ESP-NOWアダプタ](../src/espnow_transport.cpp) · [ICSNインターフェース][icsn-interfaces] · [ICSNコントローラ][icsn-controller]
- **外部ICN。** CCN-Lite上流のNDN-TLVはCMakeでv0.2と表記され、ほかにCCNx-TLVなどを選べる。ESP-NOW版から外部NDN/CCNxへ接続するには、対応するリンクの境界実装と、対象バージョンでの名前・セレクタ・署名・MTUの相互運用試験が必要。ICSNのワイヤ形式を外部CCNxに出す既存構成は、ESP32ブリッジとRaspberry PiのCEFOREゲートウェイで変換する。 [上流のsuite設定][ccnl-cmake] · [ブリッジ仕様][bridge-uart] · [CEFOREアダプタ][gw-cefore]
- **役割分担。** 2台版CCN-LiteではESP32上のProducerが固定データを応答し、外部ゲートウェイは今後の実装範囲。上流は `ccnl_set_local_producer()` でローカルコンテンツ生成を組み込める。ICSNセンサノードはローカルデータ・FIB/PIT/CSを扱う。別のESP32ブリッジはESP-NOW ↔ UARTのBase64フレーミングと構成に応じた認証を担当する。Raspberry Pi側 `MainController::onInterest()`・`onRxPacket()` は名前変換、FIB、PITのチャンク待ちとCS、CEFORE公開を担当する。ゲートウェイ側のFIBミス時にはブロードキャスト候補を作る一方、参照したブリッジの `handleUARTCommand()` はブロードキャストを拒否する。外部接続試験には静的ユニキャスト経路を入れる。ゲートウェイのTTL・チャンク処理はセンサノードの特性と区別して集計する。 [上流Producerフック][ccnl-producer] · [ICSNのセンサ処理][icsn-use] · [ブリッジ実装][bridge-main] · [ゲートウェイ制御][gw-main] · [名前変換][gw-names]

## 評価値に影響する要因

| 指標 | コードから予想される影響と分離条件 |
|---|---|
| RAM・Flashのビルド時使用量 | 固定容量配列とリレー/インターフェース配列が静的RAMに効く。Flashはリンクされたsuite、Wi-Fi、HMAC、設定・CLI・ログも含む。現行バイナリの差を製品構成の差として示し、同条件のカーネル差はリンクマップの内訳で調べる。 |
| 実行時メモリ | CCN-Liteの動的確保は占有件数・ワイヤ長とともに変化する。ICSNもキー・RIB・ペイロードや一時オブジェクトの動的領域を使う。空・高負荷・解放後の空き、最小空き、最大連続空き、スタックを比較する。 |
| FIB・PIT・CS容量 | 宣言容量、実在エントリ、実ルート数、次ホップ・要求元あたりの枠、満杯時の拒否・退避が別の量。ICSNの仮想FIB枠やCCN-Liteの静的CS枠も計上する。 |
| 処理時間 | リスト走査とハッシュ・2段階名前探索の差に、解析・文字列コピー・認証・割当が重なる。FIB検索単体、転送判断、暗号処理、I/Oを別区間で測る。 |
| 通信遅延 | 実行タスク、キュー待ち、無線フレーム長、再送、経路、キャッシュ、ログの影響が混ざる。応答元・ホップ数・再送の有無別にRTTと処理区間を比較する。 |
| 通信量 | パケット形式のサイズ差と、FIBのファンアウト、PITの転送抑制、再送、キャッシュヒットによるフレーム数差を別に集計する。 |
| データ取得成功率 | RF損失に加え、PIT満杯・満了、CS登録拒否、FIBミス、認証/counter不一致、キュー溢れが効く。送信完了・有効Data受信・期限内成功を区別する。 |
| 消費電力・消費電力量 | 無線の待機・送受信・再送とCPU上の認証・検索・ログが効く候補。現行CCN-Liteの無線で `WIFI_PS_NONE` を設定し、Arduinoループの待機条件も異なるため、同じ電源・省電力状態で待機電力と負荷時J/取得を測る。 |
| スケーラビリティ | ノード数、テーブル占有、名前の深さ、ピア数、同時Interest、ファンアウトを別々に増やす。現在の2台アダプタの固定ピアとICSNのビルド時枠は、各コアの限界と区別する。 |

ここでの差は、提供機能の差（認証、期限、外部変換、計測など）と、同じ責務を実装する方式の差（リスト走査・ハッシュ探索、要求の集約、配列と動的割当など）に分けて実験する。比較条件と計測点は [評価計画](evaluation-plan.md) に示す。

[ccnl]: https://github.com/cn-uofbasel/ccn-lite/commit/e3182a3a79ebf9cda59d81d8cf11a05f0455261d
[icsn]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/commit/be1dd32a17b8a654620b8c41132ff9e789214a21
[bridge]: https://github.com/G-Sho/ESP32-ICSN-bridge/commit/d88031cc8e7a40387b525e21d0fb428735331e2f
[gateway]: https://github.com/G-Sho/RasPi-ICSN-gateway/commit/2d9c5c27710eeb8f614ebc533ef3dcde2f18bc8c
[ccnl-cmake]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/CMakeLists.txt
[ccnl-relay-h]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/include/ccnl-relay.h
[ccnl-dispatch]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-fwd/src/ccnl-dispatch.c
[ccnl-fwd]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-fwd/src/ccnl-fwd.c
[ccnl-relay]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/src/ccnl-relay.c
[ccnl-ndn]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-pkt/src/ccnl-pkt-ndntlv.c
[ccnl-interest]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/src/ccnl-interest.c
[ccnl-prefix]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/src/ccnl-prefix.c
[ccnl-malloc]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/include/ccnl-malloc.h
[ccnl-defs]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/include/ccnl-defs.h
[ccnl-builder]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-pkt/src/ccnl-pkt-builder.c
[ccnl-unix]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-unix/src/ccnl-unix.c
[ccnl-producer]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/src/ccnl-producer.c
[icsn-readme]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/README.md
[icsn-main]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/src/main.cpp
[icsn-controller]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/controller/ESP-NOWController.cpp
[icsn-interfaces]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/tree/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/interface
[icsn-use]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/use_case/UseCaseInteractor.cpp
[icsn-generator]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/scripts/generate_node_profile.py
[icsn-fib]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access/LRUForwardingInformationBase.cpp
[icsn-pit]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access/LRUPendingInterestTable.cpp
[icsn-cs]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access/LRUContentStore.cpp
[icsn-rib-h]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access/PrefixTreeRIB.hpp
[icsn-rib]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access/PrefixTreeRIB.cpp
[icsn-lru]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access/FixedSizeLRUCache.hpp
[icsn-sensor]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/node_profiles/sensor.json
[icsn-cluster]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/node_profiles/cluster_head.json
[icsn-counter]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/controller/PeerCounterManager.hpp
[icsn-wire]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/controller/ESP-NOWControlData.hpp
[bridge-uart]: https://github.com/G-Sho/ESP32-ICSN-bridge/blob/d88031cc8e7a40387b525e21d0fb428735331e2f/docs/uart-protocol.md
[bridge-main]: https://github.com/G-Sho/ESP32-ICSN-bridge/blob/d88031cc8e7a40387b525e21d0fb428735331e2f/src/main.cpp
[gw-main]: https://github.com/G-Sho/RasPi-ICSN-gateway/blob/2d9c5c27710eeb8f614ebc533ef3dcde2f18bc8c/src/main_controller.cpp
[gw-names]: https://github.com/G-Sho/RasPi-ICSN-gateway/blob/2d9c5c27710eeb8f614ebc533ef3dcde2f18bc8c/src/name_mapper.cpp
[gw-cefore]: https://github.com/G-Sho/RasPi-ICSN-gateway/blob/2d9c5c27710eeb8f614ebc533ef3dcde2f18bc8c/src/cefore_interface.cpp
