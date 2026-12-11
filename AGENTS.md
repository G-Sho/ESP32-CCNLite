# 開発方針

- ESP32-WROOM-32E（DevKitC）を対象とし、PlatformIO、Arduino Framework、C/C++を使用する。RIOT OSは参照資料として扱う。
- CCN-Liteは `third_party/ccn-lite` のGitサブモジュールで管理する。コミットを固定し、更新時にはSHA、理由、ビルド結果を記録する。
- FIB、PIT、CS、Interest/Dataの生成・解析と転送にはCCN-Liteの既存実装を使う。ESP32固有の時刻・通信・ログはアダプタに置く。
- 上流ソースの変更は必要最小限にする。ビルド用コピーの変更も含め、対象ファイルと理由を `docs/porting.md` に記録する。
- 既存の `ESP32-ICSN-sensor-node` リポジトリは参照専用とする。比較評価では、可能な範囲でボード、SDK、無線条件を揃え、実験条件と解決済みバージョンを記録する。
- ファームウェアを変更したら `pio run -e esp32dev` で確認する。書き込み・通信・シリアルログの実機検証状況は、ビルド結果と区別して記録する。
- 現在の到達目標は単体でのNDN-TLV生成・解析とCSからのData取得。ESP-NOWは次の実装段階で追加する。
