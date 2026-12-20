# TClock-Win11

TClock-Win10からフォークしたプロジェクトです。

* Windows 11 26H2でタスクバーを他のツールで変更していない環境向け（現状は人柱向け）

## 2026/12(未) 主な変更点（v0.2.6.6）

* 【人柱用】ネイティブの時計エリアへの表示対応（サブモニターのタスクバーを含む）
* タスクバーの左右位置での、下部配置に対応
* WinUIでの描画を標準化（GDIでの描画はiniで指定）
* 動作の負荷軽減
* 拡張表示でのCPU負荷軽減（アナログ時計等の利用時メモリは増える）
* 終了時にエクスプローラーが落ちることがある不具合の修正
* 設定画面のレイアウト見直し
* そのほか軽微な修正

ネイティブの時計エリア改造は人柱用で。27H2での大規模更新の保険として入れておくことにした。そのうち上げます。

## その他

* 詳しい更新履歴は [CHANGELOG.md](CHANGELOG.md) を参照してください。
* Tclockについては [TClock2ch付属サイト(archive.org)](https://web.archive.org/web/20240528043427/http://tclock2ch.no.land.to/) を参照してください。
* Pluginによる拡張機能は [TClock-Plugin](https://github.com/dtguvdcu0/TClock-Plugin) から導入してください。
* TClock-Win11での新規機能のガイド作成中

## License（ライセンス）

TClockはGNU GPLで配布されており、本ソフトウェアもGNU GPLに従って再配布または改変可能です。
