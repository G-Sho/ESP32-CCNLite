# 開発方針

- 研究の目的はCCN-Liteと提案ICSNの比較。NWSでは実装方式・機能と予備評価、NSでは実機のメモリ・処理時間・消費電力・通信性能を扱う。
- 計測版は通信デモから分離し、共通の計測処理を保つ。ファームウェア変更時は通常3環境に加え `pio run -e memory -e memory_opt` を確認する。共有する実機ログからMACやPC固有情報を除く。

- ESP32-WROOM-32E（DevKitC）を対象とし、PlatformIO、Arduino Framework、C/C++を使用する。RIOT OSは参照資料として扱う。
- CCN-Liteは `third_party/ccn-lite` のGitサブモジュールで管理する。コミットを固定し、更新時にはSHA、理由、ビルド結果を記録する。
- FIB、PIT、CS、Interest/Dataの生成・解析と転送にはCCN-Liteの既存実装を使う。ESP32固有の時刻・通信・ログはアダプタに置く。
- 上流ソースの変更は必要最小限にする。ビルド用コピーの変更も含め、対象ファイルと理由を `docs/porting.md` に記録する。
- 既存の `ESP32-ICSN-sensor-node` リポジトリは参照専用とする。比較評価では、可能な範囲でボード、SDK、無線条件を揃え、実験条件と解決済みバージョンを記録する。
- ファームウェアを変更したら `pio run -e esp32dev -e consumer -e producer` で確認する。書き込み・通信・シリアルログの実機検証状況は、ビルド結果と区別して記録する。
- 単体テスト用の `esp32dev` を維持する。2台版の `consumer`・`producer` は固定MACへのユニキャストでNDN-TLVを送受信する。
- 研究の再開時は [docs/handover.md](docs/handover.md) を起点にする。メモリの理論値、コンパイル・リンクで確認した値、実機測定値を分けて記録する。
- 実機のMACはGit管理外の `include/espnow_config.local.h` に設定する。共有コードと手順ではリポジトリ相対のパスを使い、認証情報とビルド生成物をコミットしない。
