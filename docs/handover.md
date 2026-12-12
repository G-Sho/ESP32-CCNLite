# ESP32 CCN-Lite研究開発の引き継ぎ

更新日 2026-12-12。新しいPCでは、環境を復元して単体デモを再現した後、ESP-NOWの2台実験を優先する。これを予備実験の出発点にする。

## 目的と移植方針

ESP32-WROOM-32Eのような資源制約のある端末で、名前付きセンサデータを取得する仕組みを比較する。対照は軽量ICNリレーのCCN-Liteと、ESP-NOWセンサネットワーク向けに設計した独自ICSN。研究の中心は、FIB・PIT・CSの固定費、1件あたりの費用、同じRAM予算での有効収容数、キャッシュの効果が現れる負荷条件である。センサノードと外部ICNゲートウェイにどの機能を置くかも別の比較軸とする。

CCN-LiteはGitサブモジュールで固定し、NDN-TLV、FIB/PIT/CS、転送処理には上流の実装を使う。ESP32固有の時計と通信はアダプタで接続する。ビルド時のみ `ccnl-prefix.c` のコピーから未使用のOpenSSLインクルードを取り除く。変更理由は [移植記録](porting.md) にある。独自ICSNの元リポジトリは参照専用とし、将来の計測用差分が必要な場合は分離した実験用チェックアウトと固定コミットを用いる。

## ソフトウェア構成と参照版

| 場所 | 用途 |
|---|---|
| [platformio.ini](../platformio.ini) | `esp32dev`（単体）、`consumer`、`producer`。同じボード・SDKを使用。 |
| `third_party/ccn-lite/` | [上流コミット `e3182a3a79ebf9cda59d81d8cf11a05f0455261d`](https://github.com/cn-uofbasel/ccn-lite/commit/e3182a3a79ebf9cda59d81d8cf11a05f0455261d)。 |
| [scripts/build_ccnl.py](../scripts/build_ccnl.py)、`compat/include/` | 上流CとCアダプタをビルド。ESP-IDFとのアドレス型・ヘッダ互換を提供。 |
| `src/ccnl/`、[src/main.cpp](../src/main.cpp) | ESP32時計、NDN-TLV生成の共通処理、単体デモ、ESP-NOWリレー接続。 |
| [src/espnow_transport.cpp](../src/espnow_transport.cpp)、[src/network_main.cpp](../src/network_main.cpp) | 無線ピアと受信キュー、固定ユニキャスト、計測・シリアル操作。 |
| [include/espnow_config.h](../include/espnow_config.h) | 共有用のゼロMAC設定。実機値はGit管理外の `include/espnow_config.local.h` に定義する。 |

単体版の基点は `9d3f1c2b985e68d6ef5051ea7769899b006d8a41`。今回の引き継ぎスナップショットは2台版と調査文書を含む。過去の比較・メモリ文書の「作業ツリー」とELFハッシュは当時の分析対象を特定するために残している。新しい計測では `git rev-parse HEAD` とサブモジュールSHA、ローカル設定の識別子を記録する。

比較資料の参照版は [独自ICSNセンサノード `be1dd32a17b8a654620b8c41132ff9e789214a21`](https://github.com/G-Sho/ESP32-ICSN-sensor-node/commit/be1dd32a17b8a654620b8c41132ff9e789214a21)。外部接続の参照先は [ESP32ブリッジ `d88031cc8e7a40387b525e21d0fb428735331e2f`](https://github.com/G-Sho/ESP32-ICSN-bridge/commit/d88031cc8e7a40387b525e21d0fb428735331e2f) と [Raspberry Piゲートウェイ `2d9c5c27710eeb8f614ebc533ef3dcde2f18bc8c`](https://github.com/G-Sho/RasPi-ICSN-gateway/commit/2d9c5c27710eeb8f614ebc533ef3dcde2f18bc8c)。CCN-Lite側のビルドにはこれらのリポジトリは不要。

## ノートPCでの環境再現

| 項目 | 使用版・設定 |
|---|---|
| ボードとIDE | ESP32-WROOM-32E DevKitC、PlatformIOボードID `esp32dev`、VS Code＋PlatformIO IDE。Codexで作業を再開するときは同じフォルダを開く。 |
| PlatformIO | Core 6.2.0で確認、Espressif 32 `6.8.1`、Arduino-ESP32 `2.0.17`（パッケージ `3.20017.0`）。後者2つはプロジェクトで固定。 |
| パッケージに同梱 | ESP-IDF 4.4.7、Xtensa GCC `8.4.0+2021r2-patch5`、esptool 4.5.1。WiFiライブラリはArduino同梱版2.0.0、ESP-NOWは同梱SDK。外部`lib_deps`やESP-IDFの別インストールは不要。 |
| 実機接続 | データ通信対応USBケーブル。ポートを検出できない場合は、そのDevKitCのUSBシリアル変換チップ用ドライバを確認。モニタは115200 bps。 |

GitとVS CodeのPlatformIO IDE拡張を導入し、PlatformIOのターミナルで次を実行する。CLIだけでCoreの版を合わせる場合は、仮想環境で `python -m pip install platformio==6.2.0` を実行し、以下の `pio` を使用できる状態にする。

```sh
git clone --recurse-submodules https://github.com/G-Sho/ESP32-CCNLite.git
cd ESP32-CCNLite
git submodule status --recursive
git -C third_party/ccn-lite rev-parse HEAD
git status --short
pio --version
pio run -e esp32dev -e consumer -e producer
pio pkg list -e consumer
```

既存クローンの取得漏れは `git submodule update --init --recursive` で補う。サブモジュールSHAを上の表と照合する。PC固有の作業ディレクトリやCOMポートはビルド設定に入っていない。`.pio/` と `.vscode/` は新しい環境で生成される。ファームウェア出力は `.pio/build/<環境名>/firmware.bin`。ローカルMACは新しいPCで再設定できるので、元PCの設定や生成物のコピーは不要。実機操作は [READMEの書き込み手順](../README.md#ビルドと書き込み) と [2台接続手順](../README.md#esp-nowで2台を接続) に従う。

## 検証状況

| 種別 | 確認状況 |
|---|---|
| **実機測定・観測** | ESP32単体で `/esp32/demo` のNDN-TLV DataをCSに登録し、ローカルInterestで取得。実機ログでInterest **27 B**、Data **44 B**、ペイロード **16 B**、`[PASS] CS hit` を確認した。 |
| **ビルドから得た値** | 既存Consumer ELFのDWARFで `sizeof(ccnl_relay_s)=18,428 B`。メモリ分析に使ったICSNの既存release ELFではセンサのFIB/PIT/CS/RIB表本体は計 **3,572 B**、コントローラ内に計測バッファ **4,004 B**。ICSN ELFと参照ソースの厳密なビルド来歴は未確認。ファームウェア全体の効率差には換算しない。 |
| **理論値** | 下節の候補ビルドのサイズ、アロケータを含めた1件費用、4 KiB予算の収容数。実際のヒープ使用量・容量ではない。 |
| **実装済み・ビルド確認** | 3環境。Consumerは静的FIBとローカルPITから要求し、Producerは静的CSのDataを返す。MAC/face対応、受信キュー、PITの生成・消去、送信要求・無線完了・RTTのログ、期限/再送の呼び出しを実装済み。 |
| **実機未確認** | ESP-NOWの2台書き込み・Interest/Data往復、PITの削除・満了、RTT、連続試行での安定性。実機MACが設定されていたことから動作成功は推定しない。 |
| **未実装・未計測** | 複数ピア中継、CCN-Lite側の外部ゲートウェイ、メモリ最適化候補・容量測定ハーネス、同条件のICSNとの比較、実行時ピーク・断片化・電力。 |

## 比較に必要な実装差

- CCN-LiteのFIBはプレフィックス一致候補を線形走査し、PITは未解決Interestを集約し、CSはワイヤを保持する。face・プレフィックス・パケット等を必要時に確保する。現行の2台アプリはConsumerのPIT 1件とFIB 1件、Producerの静的CS 1件で動く。
- 独自ICSNは固定枠と開番地ハッシュを使い、FIBの2段階LPM、RIBによる実・仮想経路管理、別割当のCSペイロードを持つ。センサ版のFIB/PIT/CS/RIB枠は16/8/8/16。固定枠の費用は占有数がゼロでもかかる。長い名前、RIB、C++の中間値には追加のヒープ費用がある。
- ICSNは同名Interestの要求元をまとめても転送を抑制せず、CLIの単発InterestはローカルPITに登録しない。CCN-Liteのアプリ配信成功と揃えるには、ICSN側で認証後かつPIT処理前のData内容を観測するか、共通の要求元ハーネスを使う。
- CCN-Liteは可変長NDN-TLV、ICSNの無線データ部は各167 B。暗号、送信HMACと検証、再送、FIBファンアウトは独立の比較条件とする。ICSNは受信HMAC設定を切っても送信のHMAC生成が省略されるとは限らない。
- ICSN既存構成ではESP32ブリッジがESP-NOWとUARTを接続し、Raspberry Piが名前変換、外部CEFORE接続、チャンクなどの状態を持つ。CCN-Lite側の外部接続は後続課題。端末単体のRAMとゲートウェイ経由の転送・キャッシュは別に集計する。

[ソースファイルと関数の対応](icsn-comparison.md)

## メモリ分析の結果と研究仮説

CCN-Lite現行定数はインターフェース10、送信キュー64、生成作業バッファ8,096 B、名前配列上限64。ESP-NOW用の候補はそれぞれ **1 / 4 / 250 / 8**。

| 指標 | 現行 | 候補 |
|---|---:|---:|
| リレー固定領域 | 18,428 B（既存ELF） | 224 B（理論） |
| パケット生成の一時要求 | 8,096 B（ソース定数） | 250 B（候補定数） |
| 解析済み名前配列の保持量 | 512 B/パケット（理論） | 64 B/パケット（理論） |
| FIB/PIT/CSの1件費用 | 160 / 868 / 816 B（理論） | 160 / 420 / 368 B（理論） |

1件費用は短い名前・16 BのContent・要求元1・face共有・現行アロケータモデルの値。表だけに4 KiBを与える試算は、FIB/PIT/CSの順でCCN-Lite現行 **25 / 4 / 5**、候補 **25 / 9 / 11**、容量再設定したICSNセンサ型 **31 / 34 / 42**。ICSNのRIBと両者の他の表・I/O・スタック・処理ピークを除く。端末全体の予算による実用容量は、これらを含めて測る。キャッシュ容量の追加費用を、同じ名前集合と要求列でのCSヒット率、上流転送数、期限内成功率、取得遅延に対応付ける。 [前提・sizeof・割当式](memory-analysis.md)

## 発表に向けた作業順

| 優先順位 | 作業と完了条件 |
|---|---|
| 1月上旬までの最優先 | ノートPCで単体再現。ESP-NOW実機2台で有効Data到着・PIT `0→1→0`・再送または満了を記録し、同一条件で複数回取得できることを確認。 |
| 1月上旬までの最小予備実験 | 固定条件で空・1件・数件のFIB/PIT/CSを測る。現行CCN-Lite、少なくともインターフェースとキューを縮めた候補、固定板・SDKのICSNで、静的RAM、占有による増分、ピーク、最大連続空きを区別する。まず命名と1要求元を揃え、結果の再現に必要なバイナリ・設定・ログを残す。 |
| 1月 NWS | 予備実験から、固定費と増分、比較を左右する条件、次に検証するキャッシュ容量の仮説を示す。未実測の容量は理論値と表示する。 |
| 3月 NS | 予備実験をもとに予算と負荷を振り、同一RAM予算で検索・取得できる最大件数を測る。枠数に加え、コールド/ウォームのCS効果、必要に応じて中継・ゲートウェイあり/なしの差を示す。 |

1月と3月は2026年12月時点の次の年を想定した研究作業の目安。発表日・提出期限はここでは確定していない。[比較条件・計測点・反復案](evaluation-plan.md)

### 技術的な課題

- `CCNL_MAX_NAME_COMP=8` の候補はURI生成可能数とパーサ保持上限がずれる。7/8/9要素と250 B境界で、名前が暗黙に短くならないこと、生成・解析・照合が一致することを確かめる。上限変更は実験用構成として計測差分を記録する。
- メモリはリンク時DRAM、初期化後のヒープ、占有増分、処理中ピークを独立に測る。TLSFとheap poisoning、スタック高水位、最大連続空きを記録し、静的に確保した枠と実際に検索・取得できる件数を分ける。
- ICSNはFIBの仮想枠、RIBを含めた費用、PIT/CS満杯時の拒否、CSの同名更新を確認する。FIB/PIT/CSだけに用いた予算と、無線・キュー・スタック・RIBを含む端末全体の予算を別に報告する。
- 2台版はピア1件・役割別受信に限る。複数ホップやキャッシュ集約には追加の中継構成が必要。外部ICNの相互運用はNDN/CCNxの版、リンク、署名・名前変換を個別に確認する。
- 既存のCCN-Lite上流 `ccnl-sockunion.c` にconst修飾子のコンパイラ警告が1件ある。基準のビルドログに残す。

## 参照文書

| 文書 | 参照するとき |
|---|---|
| [README](../README.md)・[AGENTS](../AGENTS.md) | 機材の使い方、リポジトリの開発方針 |
| [porting.md](porting.md)・[espnow.md](espnow.md) | ビルド・移植差分、パケット経路とログの定義 |
| [icsn-comparison.md](icsn-comparison.md) | 比較対象のソース・関数・コミット |
| [memory-analysis.md](memory-analysis.md) | 型サイズ、固定/動的領域、理論式、容量計測 |
| [evaluation-plan.md](evaluation-plan.md) | 共通条件、シナリオ、遅延・電力・成功率 |
