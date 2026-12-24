# YouTube Broadcast via WebSocket

[日本語](README.ja.md)

An OBS Studio plugin that creates a YouTube broadcast and goes live through obs-websocket, using the YouTube account already connected in OBS.

obs-websocket cannot do this on its own: with a connected account, `StartStream` only opens a dialog asking you to set up a broadcast. This plugin opens OBS's own "Manage Broadcast" dialog, fills it in and presses the button. OBS does all the talking to YouTube, so you need no API key, and the plugin never touches your credentials.

- Supported: Windows x64, OBS Studio 33.0.3 (the only version tested)
- It relies on how the OBS dialog is built, so an OBS update may break it. When it does not recognise the dialog, it returns an error and does not go live.

## Install

1. Close OBS.
2. Download the zip from [Releases](https://github.com/tada-tsu/obs-youtube-broadcast/releases) and put the `obs-youtube-broadcast` folder from it into `C:\ProgramData\obs-studio\plugins`.
3. Open OBS and connect your YouTube account in Settings > Stream.

## Usage

Send `CallVendorRequest` with `vendorName: "obs-youtube-broadcast"`.

```json
{
  "requestType": "CallVendorRequest",
  "requestData": {
    "vendorName": "obs-youtube-broadcast",
    "requestType": "GoLive",
    "requestData": { "title": "Test", "privacy": "unlisted", "madeForKids": false, "dryRun": true }
  }
}
```

### `GetStatus`

Returns `available`, `busy`, `reason` (why it cannot be used) and `version`.

### `GoLive`

| Field | Meaning |
|---|---|
| `title` | Required, up to 100 characters |
| `description` | Description |
| `privacy` | `public` / `unlisted` / `private` |
| `latency` | `normal` / `low` / `ultraLow` |
| `category` | YouTube category ID (`20` is Gaming) |
| `dvr` | Whether viewers can rewind |
| `madeForKids` | Whether the stream is made for kids |
| `dryRun` | `true` fills in the dialog and closes it without creating a broadcast |
| `id` | Any string; returned as is in the result event |

Fields you leave out keep the value shown in the dialog. The response only says whether the request was `accepted`. The result arrives as a `GoLiveFinished` vendor event with `success`, `error` and `settings`.

To stop, use the standard `StopStream` request.

## Please note

- `GoLive` really goes live, without asking. Try `dryRun` first.
- The dialog appears briefly on screen.
- Anyone who can connect to obs-websocket can start your stream. Set a password.

## Build

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64
```

## Contributing

Bug reports and pull requests are welcome, in English or Japanese. For questions, use [Discussions](https://github.com/tada-tsu/obs-youtube-broadcast/discussions).

| Branch | Purpose | Starts from | Merges into |
|---|---|---|---|
| `develop` | Day-to-day work (default) | | `main`, at release |
| `main` | Released versions only | | |
| `feature/*` | New features | `develop` | `develop` |
| `fix/*` | Bug fixes that can wait for the next release | `develop` | `develop` |
| `hotfix/*` | Urgent fixes to a released version | `main` | `main` and `develop` |

Pull requests are merged with a merge commit. Pushing a version tag such as `0.1.0` builds the zip and publishes a release.

## License

GPL-2.0-or-later. Based on [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate). `vendor/obs-websocket-api.h` comes from [obs-websocket](https://github.com/obsproject/obs-websocket).
