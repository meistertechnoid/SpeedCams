#!/usr/bin/env python3
"""Host checks for the IDEmu virtual-car payload encoders (no IDEmu needed)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'emulator'))
import car_sim


def main():
    p = car_sim.encode_440(55.75, 37.62, 100.0, 0.0, fix=4, hdop=8, vdop=8)
    assert len(p) == 23
    d = car_sim.decode_440(p)
    assert abs(d['lat'] - 55.75) < 1e-6 and abs(d['lon'] - 37.62) < 1e-6
    assert d['fix'] == 4 and d['hdop'] == 8
    assert abs(d['speed_ms'] - 100.0 / 3.6) < 0.02
    assert d['heading_raw'] == 0
    p = car_sim.encode_440(-33.5, -70.6, 30.0, 90.0, fix=4, hdop=12)
    assert abs(car_sim.decode_440(p)['lat'] + 33.5) < 1e-6
    assert car_sim.decode_440(p)['heading_raw'] == (256 - 64) % 256

    c00 = car_sim.encode_c00(receiver=1, sats=9, hdop=8, time_of_day=123)
    assert len(c00) == 10
    dc = car_sim.decode_c00(c00)
    assert dc['receiver'] == 1 and dc['sats'] == 9 and dc['hdop'] == 8 and dc['time_of_day'] == 123
    assert car_sim.decode_c00(car_sim.encode_c00(receiver=3, sats=0))['receiver'] == 3

    d203 = car_sim.encode_203(90.0)
    assert len(d203) == 7 and d203[0] == car_sim.heading_raw(90.0)

    assert len(car_sim.encode_621(100.0)) == 2
    assert car_sim.decode_621(car_sim.encode_621(100.0)) == 100.0
    assert car_sim.decode_621(car_sim.encode_621(0.0)) == 0.0
    assert car_sim.decode_621(b'\xff\xff') is None
    raw = int.from_bytes(car_sim.encode_621(10.0), 'big')
    assert raw == 640, raw  # 10 km/h * 64 = 640, the daemon's forward threshold
    assert car_sim.encode_gear(4) == b'\x04'
    assert car_sim.encode_condition(2) == b'\x02'
    assert car_sim.encode_parking_brake(2) == b'\x02'
    assert car_sim.encode_parking_brake(1) == b'\x01'
    print('test_car_sim OK')
    return 0


if __name__ == '__main__':
    sys.exit(main())
