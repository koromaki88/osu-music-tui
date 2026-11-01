"""Duplicate visibility and live queue updates, synthetic only."""
import argparse
import hashlib
import json
from pathlib import Path
import tempfile
import wave

from tui_integration import Session, write_library
from collections_integration import saved


def exercise(player):
    with tempfile.TemporaryDirectory(prefix="osu-duplicates-", dir="/tmp/opencode" if Path("/tmp/opencode").is_dir() else None) as temporary:
        root = Path(temporary)
        paths = []
        for i in range(2):
            audio = root / f"{i}.wav"
            with wave.open(str(audio), "wb") as output:
                output.setnchannels(1); output.setsampwidth(2); output.setframerate(22050)
                output.writeframes((b"\0\0" if i == 0 else b"\1\0") * 22050 * 60)
            paths.append(audio)
        records = [{"type": "track", "stable_id": str(i), "beatmap_set_id": str(i),
                    "title": name, "artist": "Duplicates", "audio_hash": hashlib.sha256(paths[i//2].read_bytes()).hexdigest(),
                    "audio_path": str(paths[i//2]), "audio_filename": paths[i//2].name}
                   for i, name in enumerate(("Alpha", "Beta", "Gamma"))]
        library = root / "library.ndjson"
        write_library(library, records)
        config = root / "config"
        with Session(player, library, XDG_CONFIG_HOME=str(config)) as session:
            session.expect("Matches: 3", "Dups: all", "State: stopped")
            session.send("fgjfjfg")
            saved(config / "osu-player/collections/lists.json", lambda data: len(data["favorites"]) == 3)
            session.send("j\n ")
            session.expect("Now: Duplicates — Beta", "State: paused")
            session.send("D")
            session.expect("Matches: 2", "Dups: hidden", "Now: Duplicates — Beta", "State: paused")
            session.send("n")
            session.expect("Now: Duplicates — Gamma", "State: playing")
            session.send("D")
            session.expect("Matches: 3", "Dups: all")
            session.send("gp")
            session.expect("Now: Duplicates — Beta")
            session.send("/Alpha\nD")
            session.expect("Dups: hidden", "Matches: 0", "Now: Duplicates — Beta")
            session.send("J")
            session.expect("Matches: 2", "Now: Duplicates — Beta")
            session.send("r")
            session.expect("Library reloaded.", "Dups: hidden", "Matches: 2")
            session.send("FDgj\n ")
            session.expect("View: Favorites", "Dups: all", "Matches: 3", "Queue: Favorites", "Now: Duplicates — Beta", "State: paused")
            session.send("Dnp")
            session.expect("View: Favorites", "Dups: hidden", "Matches: 2", "Now: Duplicates — Beta")
            session.send("Dp")
            session.expect("Dups: all", "Matches: 3", "Now: Duplicates — Alpha", "Queue: Favorites")
            session.send("D")
            session.expect("Dups: hidden", "Matches: 2")
            session.send("q"); session.finish()
        assert json.loads((config / "osu-player/settings.json").read_text())["hide_duplicates"] is True
        with Session(player, library, XDG_CONFIG_HOME=str(config)) as session:
            session.expect("Dups: hidden", "Matches: 2", "State: stopped", "Now: No track selected")
            session.send("/D")
            session.expect("Search: D_", "Dups: hidden", "Matches: 2")  # D is text, not a global toggle.
            session.send("\x1b")
            session.expect("Dups: hidden", "Matches: 2")
            session.send("Dq"); session.finish()
        # Different hashes, same artist/title after ASCII case/whitespace normalization.
        records[0]["title"] = "  bEtA  "
        records[0]["artist"] = " duplicates "
        records[0]["audio_hash"] = hashlib.sha256(b"different-encoding").hexdigest()
        write_library(library, records)
        metadata_config = root / "metadata-config"
        with Session(player, library, XDG_CONFIG_HOME=str(metadata_config)) as session:
            session.expect("Matches: 3", "Dups: all")
            session.send("j\n mD")
            session.expect("Matches: 2", "Dups: hidden", "Now: Duplicates — Beta", "State: paused", "muted")
            session.send("n")
            session.expect("Now: Duplicates — Gamma", "State: playing")
            session.send("Dpp")
            session.expect("Matches: 3", "Dups: all", "Now:  duplicates  —   bEtA")
            session.send("q"); session.finish()
    print("Duplicate audio/artist-title PTY tests passed: listing/queue updates, pause/current retention, search, refresh, restart and no autoplay")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--player-binary", default=str(Path(__file__).resolve().parent.parent / "bin/osu-player"))
    args = parser.parse_args()
    exercise(args.player_binary)


if __name__ == "__main__":
    main()
