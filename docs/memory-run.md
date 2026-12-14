# CCN-Lite 単体メモリ評価

メモリ使用量は独自ICSNとの比較項目の一つ。表ごとの保持情報を確認し、センサ側に残す機能を考察する。通信・転送成功率やキャッシュヒット率はこの試験では測らない。

## 実行

DevKitC 1台、USB、115200 bps。無線とMAC設定は不要。リポジトリ直下のPlatformIOターミナルで実行する。COM5は実際のポートに置き換える。

今回のノートPCでは通常のPowerShellでpioがPATHに無く、既存の6.8.1にplatform.jsonが欠けていた。以下を同じPowerShellで先に実行すると、今回確認した環境とELF出力先を使える。設定はこのセッションだけに適用される。

```powershell
$env:Path = "$HOME\.platformio\penv\Scripts;$env:Path"
$env:PLATFORMIO_PLATFORMS_DIR = "$PWD\.pio\platforms"
$env:PLATFORMIO_BUILD_DIR = "$PWD\.pio\measure"
```

```powershell
git submodule update --init --recursive
pio run -e memory -e memory_opt
pio device list
pio run -e memory -t upload --upload-port COM5
pio device monitor -p COM5 -b 115200
```

モニタを開いてENを押す。1起動につき1回、ヘッダからCSのclearまでをCSVとして保存する。ROMログは除く。Ctrl+Cで閉じ、書き込みコマンドの環境を `memory_opt` に変更して同じ操作を行う。両方で同じ個体を使い、コミット、変更差分、ビルドログ、ELF、CSVを対応付けて保管する。

## 条件とログ

両環境とも同一コードで、共有するローカルfaceを1件生成する。名前は `/esp32/m001` からの連番で2階層、成分長5 Bと4 B。FIBはURIから作ったprefixと次ホップ1件、PITは生成・解析したInterestと要求元1件、CSは生成・解析したData（Content 16 B）を保持する。PITの満了処理は回さない。表ごとに累積追加し、一時バッファ解放後に記録する。

```csv
variant,table,phase,target,actual,ok,free_B,min_B,largest_B
```

- variant は memory（現行）または memory_opt（縮小）。ALLのbootはシリアル初期化と1秒待機後、initはCCN-Lite初期化とface作成後。
- fill の target はFIBで0, 1, 2, 4, 8, 16、PITとCSで0, 1, 2, 4, 8。actual は実リストの件数。clear は全削除後でfaceは維持する。正常時はヘッダを除き21行、全行 ok=1、actual=target。登録失敗時はその表の追加を打ち切る。ok=0や行の欠落がある試行は分けて保存する。件数確認は名前検索・転送の検証とは別。
- free_B は現在の空きヒープ。各表の **0件のfree_B − N件のfree_B** を動的増加量としてactualに対して描く。clearと0件を比較し、差が残る場合は再起動して再確認する。初期化分はbootとinitの差。アロケータや他タスクの影響を含む。
- min_B は起動以来の最小空きヒープで、前の表やパケット生成中の一時確保も含む。largest_B はその時点で確保できる最大連続ブロック。単位はすべてB。
- 静的RAMはPlatformIOのRAM行の使用量と率、FlashはFlash行を別途記録する。静的relayはboot以前から確保される。ヒープ差分に重ねて計上しない。[理論試算](memory-analysis.md)と照合する際は構造体のサイズ、アロケータ込みの実測、ファーム全体のビルド値を区別する。

## 最適化の範囲

`platformio.ini` の memory_opt の4定数のみ変更する。インターフェース1、送信待ち4件では複数IFやバースト時に制約がある。250 Bは生成用作業領域で、名前やTLVヘッダも入る。Contentだけで250 Bは使えない。受信長制限を保証しない。名前上限8では上流URI変換が最大7成分、NDN-TLV解析が最大8成分までを保持し、超過分が切り捨てられ得る。7/8/9成分、249/250/251 Bの境界試験、混雑時の動作は未検証。通常の通信デモには適用しない。
