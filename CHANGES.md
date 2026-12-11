- Steps: icons. `[path] text` shows a picture before a step, detail or note in the StepsOverlay, scaled down to the
  line (half again the text height, smooth and sharp). The game's own .dds files work as unpacked (uncompressed and
  BC1-BC7, also the small files that point to another one), and so do .png / .jpg / .bmp / .gif. Paths are full or
  start in %APPDATA%\Poe2MapStat\icons (or the data folder itself, or `IconFolder=` under [Steps] in settings.ini);
  upper / lower case does not matter. A picture not found is left out
- Options: a 4th pill, Imports, with *Import icons...*: a few pictures or a whole folder copied into the icons folder;
  game folders keep their path from Art\ on, so the steps' `[Art/...dds]` paths work as they are
- Options: *Open data folder* (next to *Exit app*) opens %APPDATA%\Poe2MapStat
- Campaign presets: the quest icon on every quest step (from the game's Quest table), the waypoint icon on the
  waypoint steps, the uncut support gem icon on its rewards
- Layouts, Make graph: the outlines are first sorted into the zone's base layouts by the shape of their map (turned
  and mirrored ones too), and each base layout with 2 or more runs gets its own graph (`graph.png`, `graph_1.png` ...,
  "Layout 1", "Layout 2" in the caption) instead of all layouts mixed into one; the graphs made before are replaced
- Overlays: the fonts have the right size from the start (they were small until the first zone change, e.g. when the
  app started in the hideout); the timer overlay's size now follows its width alone and the height fits its lines
- StepsOverlay: double-click opens the Steps tab with the editor on that step (or the first one shown), its folded
  section opened
- Downloads: the campaign presets come without icons; the versions with icons are `test_...`
- Options > Hotkeys: grouped under Campaign, Layout and Steps; new Previous layout / Next layout keys page the
  GraphOverlay's pictures (not set at first). Options > Imports: the explanation shows when hovering the button, and
  the Imports pill is highlighted when chosen
- Game data of patch 0.5 (from the game files, tools/update_from_game.py): Act 5 and Act 6 zones and act names (G6 is
  Act 6 now, no longer "Interlude"), 137 new area ids (maps, hideouts, league areas), Mezzanine is called Decay;
  monster base experience for levels 25-66 follows the game. Interlude and Cruel names stay for old sessions
- Campaign presets: "Campaign - Acts 1-6" replaces "Acts 1-4 and Interludes": Acts 5 and 6 from the quest data,
  optional steps marked as the game marks them, rewards checked against the game, short steps (goal, where to go,
  rewards) and a note per zone with the best damage and the best defences against its monsters; the carry run got
  Acts 5 and 6. Layout folders for Act 5 and 6 in the downloads; the Interlude groups show only if you have them
- Removed: "good exp area" on the timer overlay (the game files do not say which zones level well)
- Fixed: campaign exp/h counted level ups from earlier runs; a map continued after a PC restart could get days of
  time; Interlude towns counted as zones; loading past map sessions could crash while the Campaign or Layouts tab
  drew; the first icon import failed on a new install; a cut-short .dds icon could read past its data; nothing was
  saved when Windows shut down with the app running
