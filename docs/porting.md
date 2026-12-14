# ソフトウェア構成とESP32への移植

## 計測専用環境

`scripts/build_ccnl.py` は `memory` と `memory_opt` で共通の `src/ccnl/memory.c` を組み込む。上流の `ccnl-core/include/ccnl-defs.h` が4定数を直接定義するため、縮小版だけは `include/memory_limits.h` を全CCN-Lite C翻訳単位とアダプタに強制インクルードする。既定値の読み込み後、構造体宣言より前に4定数を統一して置き換える。上流ファイルとそのコピーへの追加変更はない。[制限と実行手順](memory-run.md)

## ディレクトリ構成

| 場所 | 役割 |
|---|---|
| `platformio.ini` | ボード、Arduinoパッケージ、アップロード・監視用の環境を指定 |
| `third_party/ccn-lite/` | 固定コミットを参照する上流のGitサブモジュール |
| `scripts/build_ccnl.py` | 上流ソースとCアダプタをそれぞれ静的ライブラリにするPlatformIOスクリプト |
| `compat/include/net/ethernet.h` | 上流のEthernetヘッダ参照をESP-IDFのlwIPヘッダに接続 |
| `include/ccnl_esp32.h` | Arduino C++から呼び出すC APIとデモ結果 |
| `src/ccnl/clock.c` | ESP32の単調時計をCCN-Liteへ提供 |
| `src/ccnl/demo.c`・`demo_packets.c` | ローカルリレーの起動、Data登録、Interest投入、取得内容の照合とリソース解放。Interest/Dataの生成は2台版でも共用 |
| `src/main.cpp` | Arduinoのエントリーポイントとシリアル出力 |

## 起動時の処理

1. `ccnl_core_init()` がNDN-TLV受信処理を登録します。単体デモではリレーのCS容量を4件、PIT容量を8件に設定します。
2. `ccnl_URItoPrefix()` と `ccnl_mkSimpleContent()` で `/esp32/demo` のDataを生成します。出力を `ccnl_ndntlv_dehead()` と `ccnl_ndntlv_bytes2pkt()` で解析し、`ccnl_content_new()` と `ccnl_cs_add()` で登録します。
3. `ccnl_mkSimpleInterest()` で同名のInterestを生成し、`ccnl_core_RX()` に `ifndx = -1`、送信元アドレスなしで投入します。上流ディスパッチャがInterestを解析し、転送処理がCSを照合します。
4. CSヒット時に `ccnl_app_RX()` が呼ばれます。コールバックで必要なバイト列をコピーし、デモ側が長さと内容を照合します。終了時は `ccnl_core_cleanup()` と各オブジェクトの解放APIで後片付けします。

この経路は、ローカルfaceからのInterest解析とCSヒットを動作確認の対象にします。ESP-NOW版のFIB、PIT、I/O接続は [espnow.md](espnow.md) に記載します。

## ビルドと互換処理

上流の `ccnl-core/src/*.c`、`ccnl-fwd/src/*.c`、`ccnl-pkt-builder.c`、`ccnl-pkt-switch.c`、`ccnl-pkt-ndntlv.c` をCとしてコンパイルします。機能フラグは `USE_SUITE_NDNTLV`、`NEEDS_PACKET_CRAFTING`、`NEEDS_PREFIX_MATCHING`、`CCNL_APP_RX` です。上流とCアダプタの間でフラグを共有し、Arduinoアプリからは公開C APIを呼びます。

- **時計**　`CCNL_UNIX` で上流の `current_time()` と `timeval` のタイマ処理を有効にします。上流とアダプタに限って `gettimeofday()` の参照を `ccnl_esp32_gettimeofday()` に置き換え、`esp_timer_get_time()` を使います。返り値の秒に1を加えるのは、上流が値の0を初期化判定に使うためです。UNIX版のリレーやソケットI/Oループはビルドに含めません。
- **ネットワークヘッダ**　`ccnl-sockunion.h` はローカルfaceのみの構成でも `<net/ethernet.h>` を読み込みます。このSDKでは同名ヘッダが提供されないため、互換ヘッダから `<lwip/prot/ethernet.h>` を参照します。ESP-NOW版で使う `sockaddr_ll` 相当の型は `compat/include/ccnl_linklayer.h` にあります。
- **CCN-Lite本体の変更箇所**　サブモジュール内のファイルは編集しません。ビルド時のみ、`src/ccnl-core/src/ccnl-prefix.c` のビルド用コピーを `.pio/build/esp32dev/ccn-lite-port/` に生成し、未使用の `<openssl/sha.h>` とその直前直後の条件行を取り除きます。初回ビルドはこのヘッダがSDKにないため失敗しました。元の記述が移植スクリプトの想定と異なる場合はビルドを停止し、上流更新時に差分を見直せるようにしています。

## 再現用のバージョン

| 項目 | 今回のバージョン |
|---|---|
| CCN-Lite | `e3182a3a79ebf9cda59d81d8cf11a05f0455261d` |
| PlatformIO Core | 6.2.0 |
| Espressif 32プラットフォーム | 6.8.1 |
| Arduino-ESP32 | 2.0.17（PlatformIOパッケージ `3.20017.0`） |
| Arduinoに同梱のESP-IDF | 4.4.7 |
| Xtensaツールチェーン | `8.4.0+2021r2-patch5` |
| esptool | 4.5.1 |
| 既存ICSNの参照コミット | `be1dd32a17b8a654620b8c41132ff9e789214a21` |

前回の調査で挙げたEspressif 32 6.12.0に代えて、開発機に導入済みで同じArduino・ESP-IDFバージョンを使う6.8.1を採用しました。測定を始める際は、参照するICSNファームウェアの実際のパッケージ版、プロファイル、タイムアウト、キャッシュ容量、暗号化条件も記録してください。

## 検証結果

Windowsで `pio run -e esp32dev -t clean` に続けて `pio run -e esp32dev` を実行し、`firmware.bin` が生成されました。PlatformIOの集計はRAM 41,708バイト（12.7%）、Flash 332,473バイト（25.4%）です。上流の `ccnl-sockunion.c` にconst修飾子に関するコンパイラ警告が1件あります。ESP32-WROOM-32E実機のログでData 44バイト、Interest 27バイト、ペイロード16バイト、`[PASS] CS hit` を確認済みです。
