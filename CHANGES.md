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
