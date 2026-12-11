# ESP32 CCN-Lite

ESP32-WROOM-32E（DevKitC）でCCN-Liteを動かし、将来のICSNとの比較評価に使うためのプロジェクトです。現在のファームウェアは、起動時にボード1台でNDN-TLVのInterestとDataを生成し、Content Store（CS）からDataを取り出せることを確認します。

## 環境構築

1. Gitと、VS CodeのPlatformIO IDE拡張またはPlatformIO Coreをインストールします。
2. リポジトリのルートでCCN-Liteのサブモジュールを取得します。

   ```sh
   git submodule update --init --recursive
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

PlatformIOでのビルドとESP32-WROOM-32E実機での `[PASS] CS hit` を確認済みです。現在のデモはローカルfaceを使用します。ESP-NOW通信と複数ノードでの転送検証は今後の段階です。

移植の詳細とバージョンの記録は [docs/porting.md](docs/porting.md) を参照してください。
