# osu! music player

A terminal music player for an existing osu!(lazer) library. Browse and search your
music, stream playback, shuffle, repeat, and optionally connect Discord or Last.fm.

> [!WARNING]
> Generative AI was heavily applied to develop the codebase for this project.
> This was intended for personal use, proceed at your own risk.

> [!IMPORTANT]
> Close lazer before indexing or refreshing. The player never modifies the original
> database or content files, and playback never starts automatically.

## Run

### AppImage

```bash
chmod +x osu-music-player-0.6.3-x86_64.AppImage
./osu-music-player-0.6.3-x86_64.AppImage tui
```

Requires Linux x86-64, glibc 2.36+, a UTF-8 locale, and working host audio. The
AppImage is self-contained; no separate .NET installation is needed. Without FUSE,
use `--appimage-extract-and-run tui`.

### Arch Linux

```bash
sudo pacman -U artifacts/arch/osu-music-player-0.6.3-1-x86_64.pkg.tar.zst
osu-player tui
```

Use an up-to-date Arch system. The native package includes the indexer and uses
system libraries and the .NET 10 runtime; no SDK or `make indexer` is needed.
Current packages are local, unsigned builds—not published downloads.
Public distribution is pending licensing review.

### Library location

The default library is `~/.local/share/osu`. To remember another location, quit
`osu-player` and edit `~/.config/osu-player/settings.json` (or
`$XDG_CONFIG_HOME/osu-player/settings.json` if set to an absolute path). Add the
`osu_directory` field to your existing settings, or create the file with:

```json
{
  "version": 1,
  "osu_directory": "/path/to/osu-data"
}
```

Use the absolute path to the directory containing `client.realm`. Remove the
field or set it to `""` to go back to `~/.local/share/osu`. For a one-time override:

```bash
osu-player tui --osu-dir "/path/to/osu-data"
```

## Main controls

| Key | Action |
|---|---|
| Up / Down, `k` / `j` | Select a track |
| Enter | Play selection |
| Space | Pause/resume |
| `n` / `p` | Next/previous |
| Left / Right, `h` / `l` | Seek backward/forward five seconds |
| `+` / `-` | Adjust volume |
| `/` | Search |
| `?` / `i` | Help / selected-track details |
| `f` / `F` | Toggle favorite / browse favorites |
| `P` / `b` | Playlists / full library |
| `s` / `R` | Toggle shuffle / cycle repeat |
| `r` | Refresh library (close lazer first) |
| `d` / `L` | Discord / Last.fm setup |
| `q` | Quit |

## Build from source

- **Build:** C++20 compiler, Make, pkg-config, FFmpeg development libraries, SDL2,
  ncursesw, json-c, libcurl 7.85+, OpenSSL libcrypto, and CA certificates.
- **Directory indexing:** .NET 10 SDK.
- **Tests:** Python 3.11+, OpenSSL CLI, and FFmpeg with MP3/Vorbis encoders.

```bash
make
make indexer
make test
./bin/osu-player tui
```

To install a private SDK: `python3 tools/install_dotnet.py`. Make prefers
`.tools/dotnet10/dotnet`; override with `DOTNET=/path/to/dotnet`.

## Documentation

- [Usage](docs/USAGE.md): controls, library refresh, saved data, and CLI commands.
- [Integrations](docs/INTEGRATIONS.md): Discord and Last.fm setup, privacy, troubleshooting.
- [Development](DEVELOPMENT.md): workflow, tests, and release checklist.
- [Architecture](docs/ARCHITECTURE.md): indexing, playback events, and background workers.
- [Packaging](docs/PACKAGING.md): building and validating each format.
- [Release validation](docs/RELEASES.md) · [Changelog](CHANGELOG.md) · [Dependency notices](packaging/THIRD_PARTY.md)
