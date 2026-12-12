# ESP-NOWによる2台間のInterest/Data通信

## 構成

| ファイル | 役割 |
|---|---|
| `platformio.ini` | 単体版とConsumer・Producerをビルド環境で切り替える |
| `include/espnow_config.h` と `include/espnow_config.local.h` | 前者に共有用の既定値、後者に各環境のSTA MACとチャネルを設定する。ローカルのヘッダはGitの管理対象外。 |
| `src/espnow_transport.cpp` | Wi-Fi STA、固定チャネル、ESP-NOW、ユニキャストピア、送受信コールバック |
| `src/ccnl/espnow_relay.c` | CCN-Liteの初期化、MACとfaceの対応、静的FIB、CS登録、パケットの投入 |
| `src/network_main.cpp` | シリアル操作、ageingの呼び出し、PIT・通信結果・RTTのログ |
| `compat/include/ccnl_linklayer.h` | ESP-IDFの `sockaddr` とファミリ位置を揃えたリンク層アドレス型 |

ICSNの `ESP-NOWController::initializeCommunication()` と `registerPeerIfNeeded()` を参考に、STAモード、明示チャネル、ピア登録を実装しました。今回の2台版は暗号化を無効にしたユニキャストを使います。ESP-NOWのデータ部は1パケット分のNDN-TLVそのもので、上限はESP-IDF 4.4.7の250バイトです。

## CCN-Liteの処理経路

1. 両ノードでESP-NOW用のインターフェースを1つ作り、相手MACを `AF_PACKET` のアドレスに入れます。上流の `ccnl_get_face_or_create()` と `ccnl_addr_cmp()` を使って同じMACを同じ静的faceに対応付けます。
2. Consumerは `ccnl_fib_add_entry()` で `/esp32/demo` をProducerのfaceへ登録します。シリアルの `i` でInterestを作り、ローカルfaceから `ccnl_core_RX()` に投入します。上流がPITエントリを作成してFIBで転送先を選び、送信フックにNDN-TLVを渡します。
3. Producerは名前付きの固定Dataを静的CSエントリとして登録します。Wi-Fi受信タスクは送信元・長さ・バイト列・受信時刻をキューへコピーし、Arduinoの `loop()` が相手faceから `ccnl_core_RX()` に投入します。上流のCSヒット経路が、Interestを受けたfaceにDataを返します。
4. Consumerは受信したDataを上流のPIT照合へ渡します。`ccnl_app_RX()` でペイロードを確認し、呼び出し後のPIT件数も照合します。ConsumerのCSへの挿入は無効にしているため、2回目以降のInterestも無線を経由します。

ESP32向けの追加内容はアダプタ、互換アドレス型、ビルド構成です。従来のOpenSSLインクルード除去は [porting.md](porting.md) のとおりです。2台版のために追加の上流ソース差分は適用していません。

## ログと測定条件

- `[TX request]` は `esp_now_send()` の即時結果、`[TX result]` は無線の送信完了コールバックです。送信完了待ちのパケットは1件までで、次の送信は先のコールバックを処理した後に受け付けます。
- `[RX]` の `bytes` は受信データ部の長さです。`dispatched` は相手MAC、長さ、外側のNDN-TLV型を確認してCCN-Liteに渡したことを示します。Consumerでは適合するDataが取得できた場合に `[PASS]` を出します。
- `rtt_us` はConsumerでInterestの生成・投入を始めた時刻から、DataがWi-Fi受信コールバックに届いた時刻までです。Producerでの処理とキュー待ちが含まれます。再送されたInterestに対するDataを取得した場合も、初回投入時刻を起点にします。
- InterestLifetimeは3000 msで、PITは最大1件です。1秒周期で既存の `ccnl_do_ageing()` を呼び、再送と満了削除を上流で行います。上流のageingは秒単位で判定するため、実際の期限通知はその周期に依存します。

## 検証範囲

PlatformIOで `esp32dev`、`consumer`、`producer` のビルドが成功しました。実機で確認済みなのは単体デモで、そのコードはコミット `9d3f1c2` にあります。2台での書き込み・通信・PITの遷移およびRTTは実機未検証です。検証手順は [README.md](../README.md) を参照してください。
