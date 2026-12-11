# Downloads

Files anyone can download and import into Poe2 | MapStat. Contributions are welcome: open a pull request that adds
files here.

## StepsPresets

Leveling steps for the **Steps** tab, one `.yaml` file per preset (zone at the start of a line, its steps under it
indented by 2 spaces; see the README of the app). Import them with **Steps → Import...**: pick one or more files, or a
folder to import every preset in it. Name the file after what it is, e.g. `Act 1-6 fast - Witch.yaml`.

`Campaign - Acts 1-6.yaml` is the walkthrough of the current campaign (patch 0.5): per zone the goal, where to go,
the rewards, and notes with the best damage and defences.

## Layouts

Layout pictures for the **Layouts** tab: zone outlines (`<seed>.png`) and graphs (`graph.png`), sorted into
`Layouts/<Act>/<Zone>/` (maps go into `Layouts/Maps/<Map>/`). Import with **Layouts → Import... → A folder**: pick
this `Layouts` folder (or any part of it) and every picture goes to the zone its folder names. Pictures already there
are skipped.

To contribute, put your pictures into the zone's folder (you find them in `%APPDATA%\Poe2MapStat\layouts`, *Open
folder* on the Layouts tab). Outlines bring their points along when you copy the zone's `Metadata` folder too.

The empty folders are made by `tools/update_from_game.py` from the game files: every zone of the current acts and
every map on the atlas (folders of zones the game dropped are removed).
