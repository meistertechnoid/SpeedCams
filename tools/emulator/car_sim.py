"""Virtual-car harness for IDEmu: publishes car GPS, C00/203 and 0x621/0x626/0x228/0xCB5 Status frames.

The built-in IDEmu MostCar has two differences from the real NBT Evo that matter for SpeedCam:
  * 0x05/0 fkt 0x621 is sent as km/h*100 instead of the real 1/64 km/h scale;
  * 0xCD/1 fkt 0xC00/0x203 are not generated at all, and its 0x440 layout swaps lat and lon.
This helper writes the payloads in the layout documented in daemon/vendor/car/gps.hpp and
daemon/vendor/car/vehicle.hpp, using the IDEmu virtual GPS/CAN state and the live MOST bridge.
It never modifies IDEmu files; status_for() is wrapped only for the duration of the run.
"""
import math
import struct
import threading
import time

TWO32 = 4294967296.0
LATLON_SCALE = 180.0 / (2 ** 31)  # 360 / 2^32: same as daemon semi32ToE7()


def _s32(raw):
    raw = int(round(raw)) & 0xFFFFFFFF
    return raw - 0x100000000 if raw & 0x80000000 else raw


def _lon_lat_raw(deg):
    return _s32(deg / 360.0 * TWO32)


def heading_raw(degrees):
    """Clockwise compass bearing -> fkt 0x440/0x203 anticlockwise 256-scale byte."""
    return (256 - int(round((degrees % 360.0) * 256.0 / 360.0))) % 256


def encode_440(lat, lon, speed_kmh=0.0, heading_deg=0.0, fix=4, hdop=8, vdop=8,
               height_m=0.0, when=None):
    """CGPS_RawData 23 bytes: lon,lat i32 (360/2^32 deg), fix/hdop/vdop, speed int16
    (0.01 m/s), heading u8 anticlockwise 256-scale, height int16 (10 m), UTC time."""
    speed = max(0, min(32767, int(round(abs(speed_kmh) / 3.6 * 100.0))))
    hgt = max(-32768, min(32767, int(round(height_m / 10.0))))
    t = when if when is not None else time.gmtime()
    year, mon, day, hh, mm, ss = t.tm_year, t.tm_mon, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec
    return struct.pack('>iiBBBhBhHBBBBB', _lon_lat_raw(lon), _lon_lat_raw(lat),
                       int(fix) & 0xFF, int(hdop) & 0xFF, int(vdop) & 0xFF, speed,
                       heading_raw(heading_deg), hgt, year & 0xFFFF, mon & 0xFF, day & 0xFF,
                       hh & 0xFF, mm & 0xFF, ss & 0xFF)


def decode_440(data):
    if len(data) != 23:
        raise ValueError('0x440 payload must be 23 bytes')
    lon, lat, fix, hdop, vdop, speed, hdg, hgt, year, mon, day, hh, mm, ss = struct.unpack(
        '>iiBBBhBhHBBBBB', data)
    return {'lat': lat * LATLON_SCALE, 'lon': lon * LATLON_SCALE, 'fix': fix, 'hdop': hdop,
            'vdop': vdop, 'speed_ms': speed / 100.0, 'heading_raw': hdg, 'height_raw': hgt,
            'utc': (year, mon, day, hh, mm, ss)}


def encode_c00(receiver=1, sats=9, hdop=8, quality=2, speed_raw=0, err_lat=25, err_lon=25,
               time_of_day=0):
    """NavigationInfo 0xCD/1 0xC00 (10 bytes). receiver 1 = 3D fix, 3 = no fix."""
    return struct.pack('>HBBBBBBH', int(speed_raw) & 0xFFFF, int(err_lat) & 0xFF,
                       int(err_lon) & 0xFF, int(receiver) & 0xFF, int(quality) & 0xFF,
                       max(0, min(14, int(sats))) & 0xFF, int(hdop) & 0xFF,
                       int(time_of_day) & 0xFFFF)


def decode_c00(data):
    if len(data) != 10:
        raise ValueError('0xC00 payload must be 10 bytes')
    speed, elat, elon, receiver, quality, sats, hdop, tod = struct.unpack('>HBBBBBBH', data)
    return {'speed': speed, 'err_lat': elat, 'err_lon': elon, 'receiver': receiver,
            'quality': quality, 'sats': sats, 'hdop': hdop, 'time_of_day': tod}


def encode_203(heading_deg, quality=0x01AA, speed_raw=0):
    """NavigationInfo 0xCD/1 0x203 (7 bytes): heading raw, altitude, quality, speed."""
    return struct.pack('>BHHH', heading_raw(heading_deg), 0, int(quality) & 0xFFFF,
                       int(speed_raw) & 0xFFFF)


def encode_621(kmh):
    """Vehicle 0x05/0 0x621: big-endian u16 in 1/64 km/h (0xFFFF invalid)."""
    raw = int(round(abs(float(kmh)) * 64.0))
    return struct.pack('>H', min(0xFFFF, raw))


def decode_621(data):
    if len(data) != 2:
        raise ValueError('0x621 payload must be 2 bytes')
    raw = struct.unpack('>H', data)[0]
    return None if raw == 0xFFFF else raw / 64.0


def encode_gear(gear):
    return struct.pack('>B', int(gear) & 0xFF)


def encode_condition(condition):
    return struct.pack('>B', int(condition) & 0xFF)


def encode_parking_brake(raw):
    """0x05/0 0xCB5 raw byte, as captured from the car: 2 = on, 1 = released."""
    return struct.pack('>B', int(raw) & 0xFF)


class CarSim:
    """Publishes virtual-car Status frames over IDEmu's MostBridge from the virtual GPS/CAN."""
    KEYS = ((0x52, 0, 0x440), (0xCD, 1, 0xC00), (0xCD, 1, 0x203),
            (0x05, 0, 0x621), (0x05, 0, 0x626), (0x05, 0, 0x228), (0x05, 0, 0xCB5))

    def __init__(self, rt, gps=None, gear=4, condition=1, parking_brake=1, interval=0.5,
                 force_unsubscribed=True, target_device=None, primary_valid=None):
        self.rt = rt
        self.gps = gps if gps is not None else getattr(rt, 'gps', None)
        self.gear = gear
        self.condition = condition
        self.parking_brake = parking_brake
        self.primary_valid = primary_valid
        self.interval = interval
        self.force_unsubscribed = force_unsubscribed
        self.target_device = target_device
        self._stop = threading.Event()
        self._thread = None
        self._lock = threading.Lock()
        self._frames = {}
        self._orig_status_for = None
        self._bridge = None
        self.counts = {key: 0 for key in self.KEYS}

    def _install(self):
        bridge = self.rt.v850.bridge
        self._bridge = bridge
        orig = bridge.car.status_for
        self._orig_status_for = orig
        watched = set(self.KEYS)

        def status_for(fblock, inst, fkt):
            if (fblock, inst, fkt) in watched:
                return None  # CarSim publishes these itself, including periodic resends.
            return orig(fblock, inst, fkt)

        bridge.car.status_for = status_for

    def _restore(self):
        if self._bridge is not None and self._orig_status_for is not None:
            try:
                self._bridge.car.status_for = self._orig_status_for
            except Exception:
                pass
        self._orig_status_for = None
        self._bridge = None

    def _publish(self, fblock, inst, fkt, data):
        bridge = self._bridge
        if bridge is None:
            return False
        try:
            from idemu.most import MostMessage
        except Exception:
            return False
        subs = bridge.subs.get((fblock, inst), {})
        dev = subs.get(fkt)
        if dev is None:
            if not self.force_unsubscribed:
                return False
            # Functions the HMI does not subscribe to (e.g. 0xCD/1 C00/203, 0x626) are addressed
            # to the observing client's device address when known; otherwise use any listener.
            dev = self.target_device
            if dev is None:
                for _k, listeners in bridge.subs.items():
                    if listeners:
                        dev = next(iter(listeners.values()))
                        break
        if dev is None:
            return False
        msg = MostMessage(dev, getattr(bridge, 'device_id', 0x2002), fblock, inst, fkt,
                          MostMessage.OP_STATUS, bytes(data))
        try:
            bridge.send_most(msg)
            self.counts[(fblock, inst, fkt)] = self.counts.get((fblock, inst, fkt), 0) + 1
            return True
        except Exception:
            return False

    def _build(self):
        if self.gps is not None:
            st = self.gps.state()
            lat, lon = float(st['lat']), float(st['lon'])
            speed_kmh = float(st['speed_kmh'])
            heading = float(st['heading'])
            fix = bool(st['fix'])
            sats = int(st['sats'])
            hdop = float(st['hdop'])
        else:
            lat, lon, speed_kmh, heading, fix, sats, hdop = 0.0, 0.0, 0.0, 0.0, False, 0, 1.0
        hdop_raw = max(1, min(25, int(round(hdop * 10))))
        now = time.gmtime()
        tod = (now.tm_hour * 3600 + now.tm_min * 60 + now.tm_sec) % 4096
        primary_fix = fix if self.primary_valid is None else bool(self.primary_valid)
        receiver = 1 if primary_fix and sats > 0 else 3
        return {
            (0x52, 0, 0x440): encode_440(lat, lon, speed_kmh, heading, 4 if primary_fix else 0,
                                         hdop_raw, hdop_raw, 0.0, now),
            (0xCD, 1, 0xC00): encode_c00(receiver, sats if primary_fix else 0, hdop_raw, 2,
                                         int(round(speed_kmh * 10)), 25, 25, tod),
            (0xCD, 1, 0x203): encode_203(heading, 0x01AA, int(round(speed_kmh * 10))),
            (0x05, 0, 0x621): encode_621(speed_kmh),
            (0x05, 0, 0x626): encode_condition(self.condition),
            (0x05, 0, 0x228): encode_gear(self.gear),
            (0x05, 0, 0xCB5): encode_parking_brake(self.parking_brake),
        }

    def step(self):
        frames = self._build()
        with self._lock:
            self._frames = frames
        sent = 0
        for (fb, inst, fkt), data in frames.items():
            if self._publish(fb, inst, fkt, data):
                sent += 1
        return sent

    def run(self):
        self._install()
        while not self._stop.is_set():
            try:
                self.step()
            except Exception:
                if not getattr(self, '_error_logged', False):
                    self._error_logged = True
                    import traceback
                    traceback.print_exc()
            self._stop.wait(self.interval)
        self._restore()

    def start(self):
        if self._thread is not None:
            return
        self._stop.clear()
        self._thread = threading.Thread(target=self.run, name='speedcam-car-sim', daemon=True)
        self._thread.start()

    def stop(self):
        self._stop.set()
        if self._thread is not None:
            self._thread.join(timeout=3)
            self._thread = None
        self._restore()

    def __enter__(self):
        self.start()
        return self

    def __exit__(self, *exc):
        self.stop()
