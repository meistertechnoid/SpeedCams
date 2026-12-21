# GPS route replay fixtures

`tests/test_route_replay.cpp` replays time-stamped GPS traces through
`nbt::cameras::Tracker` and checks the detector output, filters, grouping and
hand-off after passing.

Files:

- `camera_590096.txt` — the real OpenSpeedcam record 590096 (60 km/h, eastbound
  direction 259) used by the 0.7.x detector regression.
- `camera_590096_east.csv` — anonymized replay along the logged relative
  geometry of that drive: camera 36.3 m left of the track, approached from
  1020 m west to 160 m east at 100 km/h. The raw vehicle coordinates are not
  stored in the project; the trace uses the camera coordinates and the logged
  996 m / 36.3 m geometry.
- `camera_590096_west.csv` — the same road in the opposite direction; must not
  trigger the one-direction camera.
- `mixed_route.csv` + `mixed_cameras.txt` — neutral local grid with stationary,
  DPS post, a red-light pair, section, mobile (no limit) and average-speed
  point alerts (41/42/43; no average-speed calculation by owner decision).

CSV format: `time_s,lat,lon,bearing`. Additional real tracks can be dropped in
here without touching the detector; keep personal coordinates out of the
repository.
