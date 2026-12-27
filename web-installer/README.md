# PES18-NX web installer

A page that builds the Switch installation in the browser from the player's own Xbox 360 disc: new installation, update, optional mods.
Nothing is uploaded. It needs Chrome or Edge on a computer (it writes a ZIP or straight to the SD card).

    python tools/web_installer/stage.py NRO VERSION out/web-installer    # the site, with the port's files in bundle/
    python tools/web_installer/serve.py out/web-installer                # http://127.0.0.1:8018/, this computer only

- `game.json`: sizes and fingerprints of the original disc's files (SHA-256 of the 4 MiB blocks' SHA-256s). `default.xex` has to match before
  anything starts; every other file is checked while it is copied.
- Mods go to `switch/pes18-nx/mods/NN-name/*.cpk`. The port reads those in place of the game's files of the same name (`game_mods_folder`
  in `pes18.toml`; `[mods]` lines in the log); the folders are read by name and the last one counts. The game's own files never change.
- An update writes the port's files and the chosen mods only: `game_root`, `renut` (saves), `pes18.toml` and the shader cache stay.
- `tools/web_installer/pages/deploy.yml` is the workflow for the site's repository. Publishing is a step of its own.
