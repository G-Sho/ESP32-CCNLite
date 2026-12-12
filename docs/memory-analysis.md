# CCN-Liteと独自ICSNのRAM使用量分析

## 調査範囲と数字の読み方

| 区分 | 根拠 |
|---|---|
| **ビルド値** | ESP32向けの既存ELFのDWARF・シンボル・逆アセンブル、または同じXtensa GCC 8.4.0のlibstdc++ヘッダによる型のコンパイル結果。ESP32でのヒープ・スタック使用量を測った値とは区別する。 |
| **理論値** | 上記の型サイズに、ソースで確認した割当の個数・要求サイズ・アロケータの丸めを適用したモデル。最適化候補は現行ABIを保つ前提で計算した。 |
| **実測対象** | ヒープの実消費・ピーク・断片化、タスクのスタック、Wi-Fi内部、STLの実際の割当と解放、予算内で運用できる容量。今回の作業では実機測定やファームウェアの変更を行っていない。 |

CCN-Lite上流は [`e3182a3a79ebf9cda59d81d8cf11a05f0455261d`][ccnl-rev]。ESP32版は単体版の基点 `9d3f1c2b985e68d6ef5051ea7769899b006d8a41` と [2台版の作業ツリー](icsn-comparison.md#比較対象と根拠) を参照し、`.pio/build/consumer/firmware.elf`（SHA-256 `c74183aefec291a9994a71d78183b78ce42810e000cd2d65f7e3d17e996bb23f`）を読んだ。ICSNのソースは [`be1dd32a17b8a654620b8c41132ff9e789214a21`][icsn-rev]。型サイズには既存のローカル `release/firmware.elf`（SHA-256 `92c4ade07e6afba52ede58f4664f8a148f295ab5d840df9149eec046f133d501`）も使った。このELFが参照コミットだけから生成されたことは未確認。ELFの要素配列と型は、ソース上のsensorプロファイルの容量および型定義と照合した。両ELFのRAM総量を同条件の比較値としては扱わない。

## CCN-Liteの型と固定確保領域

既存Consumer ELFのDWARFで確認した値。Bはバイト。同じコンパイル単位のポインタと`size_t`は各4 B。

| 責務 | 型 | sizeof | 実際に保持する領域 |
|---|---|---:|---|
| FIB | `ccnl_forward_s` | 20 | プレフィックスを所有し、既存faceを参照。 |
| PIT | `ccnl_interest_s` / `ccnl_pendint_s` | 32 / 12 | 名前ごとにInterestの解析結果を保持し、待機する要求元faceごとに12 Bのノードを割当。face本体は共有。 |
| CS | `ccnl_content_s` | 24 | Dataの解析結果を所有。 |
| face | `ccnl_face_s` | 56 | MACなどを含む`sockunion` 16 Bを内包。送信待ちバッファ、断片化・スケジューラがある場合は別領域。既存の固定ピア構成ではスケジューラと断片化は無効。 |
| RIB | 独立した型なし | — | このESP32版はFIBを直接設定。 |
| 名前 | `ccnl_prefix_s` | 32 | コンポーネントポインタ、長さ、必要に応じて名前バイト列・セグメント番号を別に所有。 |
| パケット | `ccnl_pkt_s` / `ccnl_buf_s` | 96 / 12 | パケット構造体とワイヤデータは別割当。`ccnl_buf_new()` の要求は `12 + ワイヤ長` B。 |
| インターフェース | `ccnl_txrequest_s` / `ccnl_if_s` | 28 / 1,836 | 1インターフェースに送信要求の配列を持つ。キュー枠は宛先とポインタを含み、ワイヤデータは別割当。 |
| リレー全体 | `ccnl_relay_s` | **18,428** | `ifs[10]` を含む静的変数。実行時の `ifcount=1` でも10枠分を確保。 |

[リレー・face・FIB・PIT・CSの型][ccnl-core-h] · [バッファ割当][ccnl-buf] · [名前割当][ccnl-prefix] · [ESP32リレー](../src/ccnl/espnow_relay.c)

### 指定された4つの設定

現行の `build_ccnl.py` は `CCNL_UNIX` とNDN-TLVを使用し、`CCNL_ARDUINO`・`CCNL_RIOT` は選ばない。`ccnl-defs.h` の汎用分岐が適用される。以下はESP-NOW専用で、単一インターフェース、現状同様のスケジューラなし、短い名前を想定した候補。

| 定数 | 現行 | 候補 | RAMへの影響 |
|---|---:|---:|---|
| `CCNL_MAX_INTERFACES` | 10 | 1 | `CCNL_MAX_IF_QLEN` を64のままでも、リレーの静的領域は 18,428 → 1,904 B。 |
| `CCNL_MAX_IF_QLEN` | 64 | 4 | インターフェース1枠あたり 1,836 → 156 B。上と組み合わせるとリレーは **224 B、18,204 B削減**。 |
| `CCNL_MAX_PACKET_SIZE` | 8,096 | 250 | `ccnl_mkSimpleInterest()`・`ccnl_mkSimpleContent()` の一時割当の要求量を **1回あたり7,846 B削減**。保持ワイヤ長や受信キュー4枠は変更されない。 |
| `CCNL_MAX_NAME_COMP` | 64 | 8 | 解析済みNDNパケットの名前配列は 512 → 64 B。**保持パケットあたり448 B削減**。URI変換のローカル2配列も合計448 B削減する見込み。 |

リレー全体の式は `68 + インターフェース数 × (44 + 28 × キュー長)` B。候補の224 Bはこの式による理論値。`CCNL_MAX_NAME_COMP=8` では `ccnl_URItoComponents()` の生成側ループが最大7コンポーネントまで進み、受信パーサは最大8を格納する。上限超過時に名前が短く解釈される余地があるため、研究用構成では長さと階層を投入前に検証し、7/8/9の境界で生成・解析・照合を確認する。名前の深さを8以上まで比較する系列では16以上の別候補を使う。汎用分岐は定数を直接定義するため、将来の実験用ビルドで変更する際は、上流設定の小さな差分を固定して全コンパイル単位に同じ値を適用する。既存のArduino分岐には旧環境向けのI/O・時刻型の条件分岐も含まれる。 [上流定数][ccnl-defs] · [配列の型][ccnl-core-h] · [URI分解][ccnl-prefix] · [NDN解析][ccnl-ndn] · [生成処理][ccnl-builder] · [現行ビルド](../scripts/build_ccnl.py)

## CCN-Liteの動的割当と名前・Content長の影響

`d` は名前のコンポーネント数、`n` は区切りを除いたコンポーネントのバイト合計、`p` はContent長、`M` は `CCNL_MAX_NAME_COMP`、`wI/wD` はInterest/Dataのワイヤ長、`r` は異なる要求元faceの数。以下はセグメント番号なし・4 B Nonce・署名値なしの現行デモを前提とする。

| 状態 | 継続して保持する割当要求の内訳 | 1件の合計（アロケータ前） |
|---|---|---:|
| FIBの経路1件 | FIB 20、prefix 32、URI由来のポインタ配列 `4d`、長さ配列 `4d`、コンポーネントのバイト `n`。既存faceを共有。 | `52 + 8d + n` |
| PITの名前1件 | PIT 32、packet 96、prefix 32、配列2本 `4M + 4M`、ワイヤ `12+wI`、Nonceコピー `12+4`、待機ノード `12r`。 | `188 + 8M + wI + 12r` |
| CSのData 1件 | CS 24、packet 96、prefix 32、配列2本 `4M + 4M`、ワイヤ `12+wD`。 | `164 + 8M + wD` |
| 新規face 1件 | face 56。既存FIBやPITの各ポインタは各構造体サイズに計上済み。 | `56` |

`ccnl_URItoPrefix()` は実コンポーネント数で配列と名前バイトを確保する。一方、`ccnl_ndntlv_bytes2pkt()` は `ccnl_prefix_new(..., M)` を呼び、2本の配列を常に最大数で確保する。解析後の名前コンポーネント・Contentポインタは保持したワイヤバッファを参照するため、その名前やContentを別の保持コピーとして加算しない。セグメント番号を使う場合は、その値の割当も追加する。 [名前の確保・解放][ccnl-prefix] · [NDNパーサの割当とポインタ付替え][ccnl-ndn] · [PIT・待機face][ccnl-interest] · [CS登録・送信][ccnl-relay]

短い要素・短いTLV長、デモ同様の空の署名値・2バイトのLifetimeの場合、`wI ≈ 14 + 2d + n`、`wD ≈ 15 + 2d + n + p`。`/esp32/demo` では `d=2、n=9、p=16` から `wI=27`、`wD=44`。長さのエンコード幅やセレクタ・署名・メタ情報が変わる場合は実際の長さを測る。名前総バイト数一定で深さを1つ増やすと、FIBの要求量は約8 B増え、解析後PIT/CSでは `M` が固定の間は主にTLVの分だけ増える。CSのContentを1 B増やすと、節目を除いてワイヤ保持が1 B増える。要求元1件の追加は、既存faceを使う場合は12 Bとその割当管理費で済む。 [エンコード処理][ccnl-ndn] · [単体実機のワイヤ長](porting.md#検証結果)

### 処理中だけ必要な領域とキュー

- **生成。** `ccnl_mkSimpleInterest()`・`ccnl_mkSimpleContent()` は最大パケットサイズの一時領域を確保し、その領域が生きている間に出力用 `ccnl_buf_s` を確保する。27/44 Bの例でこの2割当だけの要求量はInterest 8,135 B、Data 8,152 B。候補では289 B、306 B。生成に使う既存prefixやアプリのローカル変数は別。候補の250 Bは生成バッファであり、外部フレームの受信制限は引き続き無線アダプタとC側の長さ検査で行う。 [ビルダ][ccnl-builder] · [ESP32リレー](../src/ccnl/espnow_relay.c)
- **解析・送信。** 元の受信フレームやローカル生成バッファが生存する間に、パーサがpacket・名前配列・ワイヤコピー・必要なNonceを確保する。CSヒット時や中継時の `ccnl_send_pkt()` は送信用ワイヤコピーを別に作り、`ccnl_interface_CTS()` が送信フックから戻った後に解放する。同じワイヤが受信・保持・送信の複数箇所に同時に存在する時間がある。 [NDNパーサ][ccnl-ndn] · [送信と解放][ccnl-relay]
- **スタック。** URI変換の2配列は現行512 B。Consumer ELFの `ccnl_URItoPrefix()` のXtensa `entry` は0x230（560 B）で、配列以外とABI分も含む。ESP-NOW側の `Frame` は272 Bで、Wi-FiコールバックとArduino側にそれぞれローカルのフレームがある。ログ用ローカル配列が実際に残る量は最適化・インライン化に依存するため、候補設定の差は再コンパイル結果とタスク別高水位で測る。 [URI変換][ccnl-prefix] · [フレーム型](../include/espnow_transport.h) · [コールバック](../src/espnow_transport.cpp)
- **キュー。** `xQueueGenericCreate()` の既存ELFでは管理構造は84 B。アプリのRXは4×272 B、送信完了キューは1×4 Bの列挙値で、管理構造を含む割当要求は **1,172 + 88 = 1,260 B**。これは動的に起動時に確保され、フレームがない状態でも予約される。`TxResult`（8 B）は取り出し側の型。CCN-Lite内の送信要求枠、キューが指す送信用バッファ、SDKのESP-NOW/Wi-Fi内部キューは別に数える。 [ESP32キュー定義](../src/espnow_transport.cpp) · [ESP-IDF FreeRTOS queue.c][idf-queue]

## ICSNの固定枠・STL・動的割当

値はESP32の既存 `release` ELFで確認。テンプレート内部や標準ライブラリのノード型は必要に応じて同じXtensa GCC 8.4.0で型だけを確認した。

| 責務 | 実装・タイプ | sizeof / 固定費 |
|---|---|---:|
| FIB | `LRUForwardingInformationBase` / `FIBEntry` / ハッシュ配列の参照先となる `CacheEntry` | **2,064 B** / 84 B / 120 B。センサの16枠に各8 Bのハッシュスロットと表管理・仮想関数ポインタ。 |
| PIT | `LRUPendingInterestTable` / `RequesterSet` / `CacheEntry` | **976 B** / 76 B / 112 B。8枠と各8 Bのハッシュスロット。 |
| CS | `LRUContentStore` / `CacheEntry` / `PayloadSlot` | **496 B** / 40 B / 12 B。8枠、各8 Bのハッシュスロット、8本のペイロード記録。 |
| RIB | `PrefixTreeRIB` / `std::unordered_map` / `RIBEntry` | **36 B** / 28 B / 80 B。RIBのマップノードとバケットを動的に確保。80 BはRIB値型で、マップノード全体は112 B。 |
| face相当 | `PeerCounter` / `PeerCounterManager` | **36 B** / **740 B**。20枠と鍵状態を内包して固定確保。ESP-NOW SDK内のピア状態は別。CCN-Liteのfaceに相当する共通の型は存在せず、次ホップ・要求元の識別子はテーブルにも記録する。 |
| 送受信 | `CommunicationData` / `ESP_NOWControlData` / `InputData`・`OutputData` | 167 B / 251 B / 各124 B。固定配列やC++オブジェクト本体。文字列・集合の動的領域は別。 |

実装は `FixedSizeLRUCache` の各キーに `std::string` を内包し、2×容量の`int`配列をハッシュに使う。PITとFIB/RIBの集合は `FixedNodeIdSet` で、センサでは `4×18 + 4 = 76` B。要求元や次ホップを1件増やしても4枠までは保持RAMが増えない。上限を増やすとその表の全エントリの固定費が増える。センサプロファイルの表本体（FIB/PIT/CS/RIB）の合計は **3,572 B**。同じABIでクラスタヘッドのプロファイルを代入すると、各12,816 / 6,160 / 2,896 / 36 B、合計 **21,908 B** と推定する。 RIBノード・バケット、キー・Content・ピア管理は別。参照ELFの `espNowController` は4,772 Bで、上記の `PeerCounterManager` はその内数。`systemConfig` は1,828 B。 [ICSNの実装型][icsn-dat] · [ノード識別子集合][icsn-id] · [センサプロファイル][icsn-sensor] · [クラスタヘッドプロファイル][icsn-cluster] · [ピア管理][icsn-peer] · [設定][icsn-config]

### 名前、1件の追加、パケット処理

- **名前。** 実キーの `std::__cxx11::basic_string<char>` は24 B、libstdc++の短い文字列領域は終端を除き15 B。例えば11 Bの `/esp32/demo` はテーブルの文字列オブジェクト内に収まる。16 B以上では通常 `capacity()+1` Bの動的領域が必要で、文字列の代入履歴で容量は変わる。`clear()` 後にも容量が残り得る。階層だけではキー保持量は増えないが、FIBの深い名前はRIBが仮想キーを投入し、検索がプレフィックスを生成する。RIB・FIB・PIT・CSに同じ名前があれば文字列はそれぞれが所有する。 [FIB探索とキー挿入][icsn-fib] · [RIB反映][icsn-rib] · [LRUのキー割当と削除][icsn-lru]
- **FIB/PIT追加。** ビルド時確保済みの枠が空いていて、短い名前を登録する場合、FIB/PIT表そのものに定常的な別割当が増えない場合がある。ビルド時容量を1枠増やす原価はセンサ型でFIB 128 B、PIT 120 B。RIBを伴う経路登録では、マップノード112 B要求・名前の長い場合の文字列領域・バケット配列の持分を加える。バケット配列はおおむね `4 × bucket_count` Bで、再ハッシュ時は旧・新配列が同時に存在し得る。 [LRU構造][icsn-lru] · [RIB型][icsn-rib-h] · [RIBの追加][icsn-rib]
- **CS追加。** 固定1枠当たり60 B。`LRUContentStore::storePayload()` が `p+1` Bを確保してコピーし、長い名前は別に確保する。更新は新旧ペイロードが重なる。全枠占有時の新規・同名更新の拒否も確認する。WROOM-32Eの比較は内部RAMを使用し、PSRAM対応機の結果は別にする。 [CSの実装][icsn-cs]
- **集合と中間オブジェクト。** `std::set<std::string>` 本体は24 Bで、赤黒木ノードは1要素40 Bの割当要求。同実装のMAC文字列は通常17 Bなので別に最低18 Bの文字領域が要る。`FixedNodeIdSet::toStdSet()`、`DestinationId`、`InputData/OutputData` の構築・コピーで、要求元や宛先数に比例する一時メモリが生じる。短いプレフィックスや文字列は小さいまま収まり得るが、`addressToString()` のストリーム、文字列正規化・プレフィックス生成、HMACのmbedTLSコンテキストは別に測る。 [識別子変換][icsn-id] · [受信・送信とMAC変換][icsn-controller] · [HMACコンテキスト][icsn-peer]
- **パケットとキュー。** 受信コールバックの引数はSDKのバッファを借用し、`processReceivedPacket()` が167 Bの `receivedPacket` へコピーする。`receiveMessage()` と送信生成には251 Bの中間型や宛先ごとの167 Bのパケットも現れる。センサノードはPIT/CSへワイヤ全体を保持せず、名前・要求元・内容を抽出して保存する。ICSNのセンサ受信パスはWi-Fiコールバックから直接処理し、対応するアプリRXキューは持たない。Wi-FiタスクのスタックとSDK内キュー、両方式の無線初期化差分を別に測る。ICSNの `InterestPacketTimingBuffer` はタイムスタンプ5個×200件と索引で4,004 B。参照ソースでは `ESP_NOWController` に無条件で内包され、参照したrelease ELFにもこの領域が含まれる。採取を無効にした場合も固定RAMに計上する。 [ICSNワイヤ型][icsn-wire] · [送受信パス][icsn-controller] · [コールバック][icsn-main] · [コントローラの型][icsn-controller-h] · [計測バッファ型][icsn-timing]

既存ELFの `.dram0.data + .dram0.bss` は、CCN-Lite Consumerが24,524 + 37,728 = 62,252 B、ICSN releaseが25,812 + 33,680 = 59,492 B。実行時にヒープへ取る状態はここに含まれない。ビルド機能や版が揃っていないため、この差をICNコアの効率差とは解釈しない。

## アロケータ込みの理論値

現行CCN-LiteのSDKはESP-IDF 4.4.7。ELFの `multi_heap_malloc()` は要求に12 Bを加え、`tlsf_alloc_overhead()` は4 Bを返す。これはLight heap poisoningのヘッド/末尾ガードとTLSFブロック情報に対応する。通常の分割が可能な4 Bアラインメントの正の要求 `x` に対して、この分析では **`A(x)=4 + max(12, align4(x+12))` B** をモデルとする。プール管理領域、分割できない余り、断片化、特殊アラインメント、計測設定は別。無保護の場合の基準モデルは `4 + max(12, align4(x))`。実際の消費は`malloc`要求ログと空きヒープの差を両方取る。ICSNの表でモデルを使う場合は、正式比較で同じSDK・ヒープ設定を指定する。 [ESP-IDF multi_heap][idf-heap] · [poisoning実装][idf-poison] · [TLSF丸め][idf-tlsf] · [ESP-IDFヒープ計測の解説][idf-heap-doc]

`/esp32/demo`、16 B Content、1要求元、faceは既存共有の場合。CCN-Liteの各割当を個別に丸め、ICSNでは空の固定枠が既に予約されているものとする。

| 1件・1領域 | 現行の要求量 | アロケータ込みモデル | 最適化候補 |
|---|---:|---:|---:|
| CCN-Lite FIB | 77 B / 5割当 | 160 B | 160 B |
| CCN-Lite PIT | 739 B / 8割当 | 868 B | 420 B |
| CCN-Lite CS | 720 B / 6割当 | 816 B | 368 B |
| CCN-Lite face | 56 B / 1割当 | 72 B | 72 B |
| CCN-LiteのESP-NOWアプリキュー2本 | 1,260 B / 2割当 | 1,292 B | 1,292 B |
| ICSN FIB/PIT追加 | 固定枠128 / 120 B。短い名前は枠内。 | 追加ヒープ0 Bの条件あり | — |
| ICSN CS追加 | 固定枠60 Bとペイロード17 B | 固定枠60 Bに加えヒープ36 B | — |
| ICSN RIB追加 | ノード112 B、バケット持分別 | ノード128 B、バケット持分別 | — |
| ICSNの一時的なMAC集合の1要素 | ノード40 B＋文字列18 B（2割当） | 92 B。集合本体24 Bは別。 | — |

同じモデルで、CCN-Lite生成時の最大パケット作業領域単体は8,112 B相当から268 B相当へ下がる。生成済みワイヤ、名前、解析、送信の割当と重なる時間は、別途ピークを測る。`heap_caps_get_free_size()` は空き、`heap_caps_get_largest_free_block()` は単発の最大割当可能量の指標であり、要求量の総和とは一致しない。 [ESP-IDFヒープ計測][idf-heap-doc]

## 同一RAM予算での容量評価

### 予算と比較条件

**表だけの容量とノード全体の容量を両方報告する。** 表だけの予算には表の静的枠と動的なエントリ、名前、Contentを含める。経路投入でRIBを使う場合はRIBも含めた値を併記する。ノード全体の予算には、リレー・face・インターフェースと無線、タスクスタック、プールとキュー、処理中に必要な余裕を含める。スタックやキューを起動後ヒープ差として計上済みなら再加算しない。内部RAMの静的領域とヒープ実消費は別採取し、一つの同じ単位と境界に揃える。

以下は**表だけに4,096 Bを割り当てた場合の理論例**。一度に1種類だけを埋め、11 Bの短い名前、16 B Content、1要求元、face共有とする。ICSNは実験用に選んだ容量の全枠を課金する。表用の入力ハーネス、他の表、RIB、既存face、スタック、パケット処理ピークは除外した。設定既定の収容数には読み替えない。

| 表 | CCN-Lite現行定数 | CCN-Lite候補 | ICSNセンサ型で容量再設定 |
|---|---:|---:|---:|
| FIB | 25 | 25 | 31 |
| PIT | 4 | 9 | 34 |
| CS | 5 | 11 | 42 |

CCN-Liteの上限は前表の動的費用で予算を割った整数部。ICSNは表管理16 Bを引き、FIB 128 B、PIT 120 B、CS 96 Bで割る。実経路のICSN FIBにはRIBも含めると、短い名前の1経路に最低でもFIB枠128 BとRIBノード128 Bを消費し、4,096 Bで15件程度が一つの目安になる。実際はバケットの再確保、経路に対応する仮想キー、探索で追加されたキー、初期設定経由の枠を観測する。二台版のCCN-Liteの現行アプリ設定はConsumerのPIT最大1件、ProducerのCS最大1件、FIB初期登録1件なので、この表を測るには後日の実験用構成が必要。 [CCN-Liteアプリ容量](../src/ccnl/espnow_relay.c) · [ICSN設定型][icsn-config]

### 測定プロトコル

1. **基準とピークを分ける。** 同一WROOM-32E、同一SDK、ログと暗号・計測オプションを揃える。ELF/mapの内部DRAMに載る `.bss/.data` を確認する。起動直後、Wi-Fiとアダプタ初期化後、空テーブル、充填後、同じテーブル状態で受信・返送を処理中、削除後を採取する。割当元を特定する試験と、追加の計測バッファを省いた最終確認を別々に行う。
2. **1種類ずつ埋める。** FIBは一意な名前と共通face・次ホップ、PITは未応答の一意なInterestと明示した期限、CSは異なる名前・固定データで既存APIから投入する。FIBは「直接データプレーン」と「通常のRIB経由」を別条件にする。PITの充填中は満了の影響を排除する試験と、満了・再送を有効にして持続可能件数を見る試験を分ける。CSは名前ごとの取得・内容一致を確認し、退避や未登録を容量に数えない。
3. **名前とファンアウトを変える。** 名前長11、15、16、32、63 Bなど、同じ長さで深さを変更、Content長0・8・16・19 B、要求元1・2・4件を例とする。短い名前とSSO境界を比較し、ワイヤ上限を超えるものは除外する。仮想FIB、複数face、CSの同名更新、PITの追加要求元、キーの削除と再登録を独立に実施する。候補の名前深さ境界は別系列にする。
4. **費用を計測する。** `heap_caps_get_info()` と空き・最小空き・最大連続空きを内部8ビットRAMで測る。計測用ビルドではヒープトレースまたは割当フックで要求サイズ・回数・寿命・呼出元を捕捉する。FreeRTOSのタスク別スタック高水位はAPIが返す単位を固定SDKで確認し、バイトへ揃える。最小空きは起動以降の値なので試験ごとに再起動するか区間計測を用意する。ESP-NOWとC++一時値のピークは、同じ負荷をかける区間で捕捉する。 [ESP-IDFヒープ計測][idf-heap-doc] · [ICSNの既存メモリ計測][icsn-mem]
5. **実用容量を確定する。** 設定枠数と占有を別々に記録し、上限候補の前後で要求成功率・再登録可能性を反復する。最大保持数は、全キーが検索・取得でき、割当失敗がなく、対象ワークロードの処理ピークと最大連続空きの下限を満たす最大件数とする。ICSNはビルド時容量を変えるため、候補ごとにELFを固定して確認する。最後にFIB/PIT/CSを同時に埋め、実用的な容量の組合せを報告する。

実際の検証結果には、ソースコミット、バイナリのハッシュとビルドフラグ、各表の実・仮想枠、論理件数、定常時/ピークRAM、最大連続空き、割当失敗、名前とContentの長さ、要求元数、RFの有無を添える。基本ワークロードやログ方法は [評価計画](evaluation-plan.md) と共用する。

[ccnl-rev]: https://github.com/cn-uofbasel/ccn-lite/commit/e3182a3a79ebf9cda59d81d8cf11a05f0455261d
[icsn-rev]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/commit/be1dd32a17b8a654620b8c41132ff9e789214a21
[ccnl-core-h]: https://github.com/cn-uofbasel/ccn-lite/tree/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/include
[ccnl-defs]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/include/ccnl-defs.h
[ccnl-buf]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/src/ccnl-buf.c
[ccnl-prefix]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/src/ccnl-prefix.c
[ccnl-ndn]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-pkt/src/ccnl-pkt-ndntlv.c
[ccnl-builder]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-pkt/src/ccnl-pkt-builder.c
[ccnl-interest]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/src/ccnl-interest.c
[ccnl-relay]: https://github.com/cn-uofbasel/ccn-lite/blob/e3182a3a79ebf9cda59d81d8cf11a05f0455261d/src/ccnl-core/src/ccnl-relay.c
[icsn-dat]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/tree/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access
[icsn-id]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access/FixedNodeIdSet.hpp
[icsn-sensor]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/node_profiles/sensor.json
[icsn-cluster]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/node_profiles/cluster_head.json
[icsn-peer]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/controller/PeerCounterManager.hpp
[icsn-config]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/config/Config.hpp
[icsn-fib]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access/LRUForwardingInformationBase.cpp
[icsn-rib]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access/PrefixTreeRIB.cpp
[icsn-lru]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access/FixedSizeLRUCache.hpp
[icsn-rib-h]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access/PrefixTreeRIB.hpp
[icsn-cs]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/infrastructure/data_access/LRUContentStore.cpp
[icsn-controller]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/controller/ESP-NOWController.cpp
[icsn-controller-h]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/controller/ESP-NOWController.hpp
[icsn-main]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/src/main.cpp
[icsn-timing]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/performance/InterestPacketTimingBuffer.hpp
[icsn-wire]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/lib/ICSN/controller/ESP-NOWControlData.hpp
[icsn-mem]: https://github.com/G-Sho/ESP32-ICSN-sensor-node/blob/be1dd32a17b8a654620b8c41132ff9e789214a21/src/MemoryStats.cpp
[idf-queue]: https://github.com/espressif/esp-idf/blob/v4.4.7/components/freertos/queue.c
[idf-heap]: https://github.com/espressif/esp-idf/blob/v4.4.7/components/heap/multi_heap.c
[idf-poison]: https://github.com/espressif/esp-idf/blob/v4.4.7/components/heap/multi_heap_poisoning.c
[idf-tlsf]: https://github.com/espressif/esp-idf/blob/v4.4.7/components/heap/heap_tlsf.c
[idf-heap-doc]: https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/system/heap_debug.html
