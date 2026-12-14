# ESP32 CCN-Lite

研究再開時は [引き継ぎと5環境のビルド手順](docs/handover.md) を参照してください。CCN-Liteと提案ICSNの実装方式・機能を比較し、メモリ、処理時間、消費電力、通信性能を評価します。[最適化版の実機CSV](docs/results/memory_opt-2026-12-12.csv) を収録しています。現行版のCSVは未取得です。

ESP32-WROOM-32E（DevKitC）でCCN-Liteを動かし、将来のICSNとの比較評価に使うためのプロジェクトです。単体テスト用の `esp32dev` と、ESP-NOWを使う `consumer`・`producer` の3つのPlatformIO環境があります。

別のPCで研究を再開する場合は [引き継ぎ](docs/handover.md) を参照してください。

## 環境構築

1. Gitと、VS CodeのPlatformIO IDE拡張またはPlatformIO Coreをインストールします。
2. GitHubからサブモジュール込みでクローンし、そのフォルダをVS Codeで開きます。既存のチェックアウトでは `git submodule update --init --recursive` を実行します。

   ```sh
   git clone --recurse-submodules https://github.com/G-Sho/ESP32-CCNLite.git
   cd ESP32-CCNLite
   git submodule status
   ```

3. `third_party/ccn-lite` のコミットが `e3182a3a79ebf9cda59d81d8cf11a05f0455261d` であることを確認します。

`platformio.ini` は `esp32dev`、Espressif 32 6.8.1、Arduino-ESP32 2.0.17（パッケージ `3.20017.0`、ESP-IDF 4.4.7）を指定します。ビルドに使うパッケージはPlatformIOが取得します。

## ビルドと書き込み

ESP32をデータ通信対応のUSBケーブルで接続します。CLIでは以下を順に実行してください。ポートを自動検出できない場合は、一覧にあるボードのポートを `--upload-port` および `--port` で指定します。

```sh
pio run -e esp32dev
pio device list
pio run -e esp32dev -t upload
pio device monitor -e esp32dev
```

VS Codeでは、PlatformIOの **Project Tasks → esp32dev** から **Build**、**Upload**、**Monitor** を実行できます。ファームウェアは `.pio/build/esp32dev/firmware.bin` に生成されます。

## 動作確認

115200 bpsでシリアルモニタを開き、DevKitCの **EN** ボタンでリセットします。起動ごとにデモを1回実行します。以下はESP32-WROOM-32E実機で確認した出力です。括弧内のワイヤ長はエンコーダの出力から表示されます。

```text
[CCN-Lite] ESP32 local NDN-TLV demo
[CS] registered /esp32/demo (Data wire bytes: 44)
[Interest] /esp32/demo (wire bytes: 27)
[Data] hello from ESP32 (16 payload bytes)
[PASS] CS hit
```

`[PASS] CS hit` は、CCN-Liteのローカル受信コールバックに届いたDataの長さと内容が登録時の値に一致したことを示します。`[FAIL]` が出た場合は、続くメッセージで失敗した処理を確認できます。

単体版はESP32-WROOM-32E実機で `[PASS] CS hit` を確認済みです。動作確認時の単体版は、ビルド設定の余分な行を修正したコミット `9d3f1c2` から取得できます。

## ESP-NOWで2台を接続

1. ESP32を2台USB接続します。ボードを1台ずつ挿して `pio device list` を実行し、どちらのポートかを控えます。以下はConsumerが `COM3`、Producerが `COM4` の例です。
2. 各環境を書き込んで115200 bpsのモニタを開き、**EN** を押します。`[MAC] STA xx:xx:xx:xx:xx:xx` に各ボードのMACが表示されます。初回はMAC未設定のため `[CONFIG]` が表示され、無線通信の開始前に止まります。

   ```sh
   pio run -e consumer -t upload --upload-port COM3
   pio device monitor -e consumer --port COM3
   ```

   モニタを閉じてから、Producer側も書き込みます。

   ```sh
   pio run -e producer -t upload --upload-port COM4
   pio device monitor -e producer --port COM4
   ```

3. `include/espnow_config.local.h` を作り、下記の例のゼロを実機のSTA MACに置き換えます。このファイルはGitの管理対象外です。Consumer環境は `producer_mac`、Producer環境は `consumer_mac` を宛先として使います。両方のファームウェアで同じ `channel` を使用します。公開される既定値は [include/espnow_config.h](include/espnow_config.h) にあります。

   ```cpp
   #pragma once
   namespace espnow_config {
   constexpr char consumer_mac[] = "00:00:00:00:00:00";
   constexpr char producer_mac[] = "00:00:00:00:00:00";
   constexpr unsigned channel = 1;
   }
   ```
4. モニタを閉じ、同じコマンドで両ボードに再書き込みします。Producer側のモニタで `[CS] registered /esp32/demo` を確認します。Consumer側のモニタで `[Ready]` が表示されたら、半角の **i** を1回入力します。連続して試す場合は、前の結果が出てから次の **i** を入力します。

### ESP-NOWの成功判定

Consumer側の想定ログです。送信結果と受信の表示順は、コールバックの到着順によって前後します。

```text
[TX request] Interest bytes=27 status=ESP_OK
[Interest] /esp32/demo bytes=27
[PIT] Interest 0 -> 1
[TX result] Interest bytes=27 link=success
[RX] Data bytes=44 status=dispatched
[PIT] Data 1 -> 0
[PASS] Data payload verified, bytes=16 rtt_us=<測定値>
```

Producer側では `[RX] Interest bytes=27 status=dispatched`、`[TX request] Data bytes=44 status=ESP_OK`、`[TX result] Data bytes=44 link=success` が目印です。`[PASS]` はConsumerが期待する16バイトのDataを取得し、PITが1件から0件になったことを示します。Producerを停止して **i** を入力すると、再送と `[PIT] expiry 1 -> 0`、`[FAIL] Interest timed out` を確認できます。

過去に2台間の通信成功を確認しています。現行版での再現、連続試行、PIT満了は未確認です。[引き継ぎ](docs/handover.md) を参照してください。

無線を使わない [メモリ評価の実行手順とCSVの読み方](docs/memory-run.md) は、専用環境 `memory` と `memory_opt` を対象とします。

## 調査資料

- [引き継ぎと次の作業](docs/handover.md)
- [移植構成・依存関係](docs/porting.md)と[ESP-NOWの実装](docs/espnow.md)
- [独自ICSNとの実装比較](docs/icsn-comparison.md)と[比較実験計画](docs/evaluation-plan.md)
- [メモリ使用量の分析・同一予算での容量試算](docs/memory-analysis.md)
