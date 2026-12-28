# GPS route replay fixtures

`tests/test_route_replay.cpp` replays time-stamped GPS traces through
`nbt::cameras::Tracker` and checks the detector output, filters, grouping and
hand-off after passing.

Files:

- `mixed_route.csv` + `mixed_cameras.txt` — neutral local grid with stationary,
  DPS post, a red-light pair, section, mobile (no limit) and average-speed
  point alerts (41/42/43; no average-speed calculation by owner decision).

Synthetic single-camera checks (including camera 590096) live in
`tests/test_camera_tracker.cpp`; no personal or real drive tracks are stored
here.

CSV format: `time_s,lat,lon,bearing`. Additional real tracks can be dropped in
here without touching the detector; keep personal coordinates out of the
repository.
