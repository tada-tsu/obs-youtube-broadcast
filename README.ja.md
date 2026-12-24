# YouTube Broadcast via WebSocket

[English](README.md)

OBSに接続済みのYouTubeアカウントで、配信枠の作成と配信開始を obs-websocket から行うためのプラグイン。

OBS標準の「配信の管理」画面を開き、値を入れてボタンを押すだけです。YouTubeとの通信はOBS自身が行うので、APIキーは不要で、このプラグインは認証情報に触れません。

- 対象: Windows x64、OBS 33.0.3
- OBSの画面の作りに依存するため、OBSの更新で動かなくなることがあります。

## 入れ方

1. OBSを閉じる。
2. [Releases](https://github.com/tada-tsu/obs-youtube-broadcast/releases) からzipを取り、中の `obs-youtube-broadcast` フォルダを `C:\ProgramData\obs-studio\plugins` に置く。
3. OBSを開く。OBSの設定の「配信」で、YouTubeのアカウントを接続しておく。

## 使い方

`CallVendorRequest` を `vendorName: "obs-youtube-broadcast"` で呼びます。

### `GetStatus`

`available`、`busy`、`reason`（使えない理由）、`version` を返します。

### `GoLive`

| 項目 | 内容 |
|---|---|
| `title` | 必須。100文字まで |
| `description` | 説明文 |
| `privacy` | `public` / `unlisted` / `private` |
| `latency` | `normal` / `low` / `ultraLow` |
| `category` | YouTubeのカテゴリID（ゲームは `20`） |
| `dvr` | 巻き戻しを許すか |
| `madeForKids` | 子ども向けか |
| `dryRun` | `true` なら値を入れるだけで、枠を作らずに閉じる |
| `id` | 結果のイベントにそのまま付けて返す文字列 |

`title` 以外を省くと、画面に出ている値のまま使います。応答は受け付けたかどうか（`accepted`）だけで、結果は `GoLiveFinished` イベント（`success`、`error`、`settings`）で届きます。

配信の停止は obs-websocket 標準の `StopStream` を使います。

## ビルド

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64
```

## 気をつけること

- `GoLive` は確認なしで本当に配信を始めます。まず `dryRun` で試してください。
- OBSの画面に触るため、始めるときに「配信の管理」画面が一瞬出ます。
- obs-websocket につなげる人は誰でも配信を始められます。パスワードを設定してください。

## 開発に参加するには

不具合の報告もPull requestも、英語か日本語で歓迎します。質問は [Discussions](https://github.com/tada-tsu/obs-youtube-broadcast/discussions) へどうぞ。

| ブランチ | 用途 | 分ける元 | 戻す先 |
|---|---|---|---|
| `develop` | 普段の作業（default） | | リリース時に `main` |
| `main` | 公開した版だけ | | |
| `feature/*` | 新しい機能 | `develop` | `develop` |
| `fix/*` | 次のリリースまで待てる修正 | `develop` | `develop` |
| `hotfix/*` | 公開した版を急いで直す | `main` | `main` と `develop` |

Pull requestはマージコミットで取り込みます。`0.1.0` のようなバージョンのタグを送ると、zipが作られてReleasesに載ります。

## ライセンス

GPL-2.0-or-later。[obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate) を土台にしています。`vendor/obs-websocket-api.h` は obs-websocket のものです。
