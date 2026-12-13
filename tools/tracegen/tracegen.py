"""Synthetic trace generator for WrisFlick (trace format v1, see docs/trace-format.md).

A scenario is a timeline of wrist poses (pitch/roll), accelerometer pulses and UI
actions. The generator samples it the way a Wear OS watch delivers data today:
rotation at 100 Hz and accelerometer at 50 Hz, as two interleaved streams.

Everything is deterministic: noise comes from a seeded RNG, and every value is
rounded to float32 before it is written, so regenerating gives byte-identical files.
Standard library only.
"""

from __future__ import annotations

import math
import random
import struct
from dataclasses import dataclass, field

G = 9.80665  # standard gravity, m/s^2

ROT_PERIOD_NS = 10_000_000   # 100 Hz, matches registerListener(..., 10_000 us)
ACC_PERIOD_NS = 20_000_000   # ~50 Hz, SENSOR_DELAY_GAME
ACC_PHASE_NS = 3_000_000     # accel samples are offset from rotation samples


# ---------------------------------------------------------------- float32 helpers

def f32(x: float) -> float:
    """Round a Python float (float64) to the nearest float32."""
    return struct.unpack("<f", struct.pack("<f", x))[0]


def fmt(x: float) -> str:
    """Format a float32 value with 9 significant digits (exact round-trip)."""
    s = "%.9g" % f32(x)
    return "0" if s in ("0", "-0") else s


# ---------------------------------------------------------- orientation math

def up_vector(pitch: float, roll: float) -> tuple[float, float, float]:
    """World 'up' expressed in device coordinates for a given pitch/roll.

    Chosen so Android's getOrientation returns exactly these angles:
    pitch = asin(-u_y), roll = atan2(-u_x, u_z).
    """
    cp = math.cos(pitch)
    return (-cp * math.sin(roll), -math.sin(pitch), cp * math.cos(roll))


def quat_from_pitch_roll(pitch: float, roll: float) -> tuple[float, float, float, float]:
    """Quaternion (x, y, z, w) rotating device -> world, with azimuth 0."""
    u = up_vector(pitch, roll)                       # row 3 of R
    n = math.hypot(u[1], u[2])
    r2 = (0.0, u[2] / n, -u[1] / n)                  # row 2: horizontal, R[1] = 0 -> azimuth 0
    r1 = (r2[1] * u[2] - r2[2] * u[1],               # row 1 = row 2 x row 3
          r2[2] * u[0] - r2[0] * u[2],
          r2[0] * u[1] - r2[1] * u[0])
    m = (r1, r2, u)
    return _quat_from_matrix(m)


def _quat_from_matrix(m) -> tuple[float, float, float, float]:
    """Shepperd's method; returns a unit quaternion with w >= 0."""
    tr = m[0][0] + m[1][1] + m[2][2]
    if tr > 0:
        s = math.sqrt(tr + 1.0) * 2
        w, x = 0.25 * s, (m[2][1] - m[1][2]) / s
        y, z = (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s
    elif m[0][0] > m[1][1] and m[0][0] > m[2][2]:
        s = math.sqrt(1.0 + m[0][0] - m[1][1] - m[2][2]) * 2
        w, x = (m[2][1] - m[1][2]) / s, 0.25 * s
        y, z = (m[0][1] + m[1][0]) / s, (m[0][2] + m[2][0]) / s
    elif m[1][1] > m[2][2]:
        s = math.sqrt(1.0 + m[1][1] - m[0][0] - m[2][2]) * 2
        w, x = (m[0][2] - m[2][0]) / s, (m[0][1] + m[1][0]) / s
        y, z = 0.25 * s, (m[1][2] + m[2][1]) / s
    else:
        s = math.sqrt(1.0 + m[2][2] - m[0][0] - m[1][1]) * 2
        w, x = (m[1][0] - m[0][1]) / s, (m[0][2] + m[2][0]) / s
        y, z = (m[1][2] + m[2][1]) / s, 0.25 * s
    if w < 0:
        x, y, z, w = -x, -y, -z, -w
    n = math.sqrt(x * x + y * y + z * z + w * w)
    return (x / n, y / n, z / n, w / n)


def android_pitch_roll(q) -> tuple[float, float]:
    """Python port of AOSP getRotationMatrixFromVector + getOrientation (pitch, roll).

    Used only to self-check the generator; the real reference lives in Kotlin/C++.
    """
    q1, q2, q3, q0 = q
    sq_q1, sq_q2 = 2 * q1 * q1, 2 * q2 * q2
    q1_q3, q2_q0 = 2 * q1 * q3, 2 * q2 * q0
    q2_q3, q1_q0 = 2 * q2 * q3, 2 * q1 * q0
    r6 = q1_q3 - q2_q0
    r7 = q2_q3 + q1_q0
    r8 = 1 - sq_q1 - sq_q2
    return (math.asin(max(-1.0, min(1.0, -r7))), math.atan2(-r6, r8))


# ------------------------------------------------------------------- scenario

@dataclass
class _PoseKey:
    t_ns: int
    pitch: float
    roll: float


@dataclass
class _Pulse:
    t_ns: int          # start
    width_ns: int      # positive lobe duration
    peak: float        # added m/s^2 at the top of the positive lobe
    rebound: float     # depth of the negative lobe that follows (m/s^2, >= 0)
    axis: tuple        # device-frame unit vector the pulse acts along


@dataclass
class _Shake:
    t_ns: int
    dur_ns: int
    amp: float         # m/s^2
    hz: float
    axis: tuple


@dataclass
class Scenario:
    """Builder for a synthetic trace. Times are in seconds in the API, ns inside."""

    name: str
    description: str
    seed: int = 1
    duration_s: float = 5.0
    display_rotation: int = 0  # 0 or 180; written as metadata only when 180
    rot_noise_rad: float = 0.002
    acc_noise: float = 0.05
    _poses: list = field(default_factory=list)
    _pulses: list = field(default_factory=list)
    _shakes: list = field(default_factory=list)
    _ui: list = field(default_factory=list)
    _notes: list = field(default_factory=list)

    def __post_init__(self):
        assert "," not in self.description and "\n" not in self.description
        self._poses.append(_PoseKey(0, 0.0, 0.0))

    # --- timeline API (angles in degrees, times in seconds) ---------------
    def pose(self, t: float, pitch_deg: float = 0.0, roll_deg: float = 0.0):
        """Wrist reaches this pose at time t (linear ramp from the previous key)."""
        tn = _ns(t)
        assert tn >= self._poses[-1].t_ns, "pose keys must be in time order"
        self._poses.append(_PoseKey(tn, math.radians(pitch_deg), math.radians(roll_deg)))
        return self

    def hold(self, until: float):
        """Stay at the current pose until time `until`."""
        last = self._poses[-1]
        return self.pose(until, math.degrees(last.pitch), math.degrees(last.roll))

    def clench(self, t: float, peak: float = 5.5, width: float = 0.08,
               rebound: float = 2.0, axis=(0.0, 0.0, 1.0)):
        """Short biphasic accelerometer pulse, the signature of a hand clench."""
        self._pulses.append(_Pulse(_ns(t), _ns(width), peak, rebound, axis))
        return self

    def shake(self, t: float, dur: float = 0.6, amp: float = 22.0, hz: float = 5.0,
              axis=(1.0, 0.0, 0.0)):
        self._shakes.append(_Shake(_ns(t), _ns(dur), amp, hz, axis))
        return self

    def ui(self, t: float, action: str, arg: str = ""):
        assert action in ("CALIBRATE", "TAP", "CROWN", "LONG_PRESS")
        self._ui.append((_ns(t), action, arg))
        return self

    def note(self, t: float, text: str):
        assert "," not in text and "\n" not in text
        self._notes.append((_ns(t), text))
        return self

    # --- sampling ----------------------------------------------------------
    def _pose_at(self, t_ns: int) -> tuple[float, float]:
        keys = self._poses
        if t_ns >= keys[-1].t_ns:
            return keys[-1].pitch, keys[-1].roll
        for a, b in zip(keys, keys[1:]):
            if a.t_ns <= t_ns <= b.t_ns:
                if b.t_ns == a.t_ns:
                    return b.pitch, b.roll
                f = (t_ns - a.t_ns) / (b.t_ns - a.t_ns)
                return a.pitch + f * (b.pitch - a.pitch), a.roll + f * (b.roll - a.roll)
        return keys[0].pitch, keys[0].roll

    def _extra_accel(self, t_ns: int) -> tuple[float, float, float]:
        ex = [0.0, 0.0, 0.0]
        for p in self._pulses:
            dt = t_ns - p.t_ns
            if 0 <= dt < p.width_ns:                      # positive half-sine
                mag = p.peak * math.sin(math.pi * dt / p.width_ns)
            elif p.width_ns <= dt < 2 * p.width_ns:       # negative rebound
                mag = -p.rebound * math.sin(math.pi * (dt - p.width_ns) / p.width_ns)
            else:
                continue
            for i in range(3):
                ex[i] += mag * p.axis[i]
        for s in self._shakes:
            dt = t_ns - s.t_ns
            if 0 <= dt < s.dur_ns:
                mag = s.amp * math.sin(2 * math.pi * s.hz * dt / 1e9)
                for i in range(3):
                    ex[i] += mag * s.axis[i]
        return tuple(ex)

    def rows(self) -> list[list[str]]:
        rng = random.Random(self.seed)
        end = _ns(self.duration_s)
        events = []  # (t_ns, order, row) ; order breaks ties deterministically

        t = 0
        while t <= end:
            pitch, roll = self._pose_at(t)
            pitch += rng.gauss(0, self.rot_noise_rad)
            roll += rng.gauss(0, self.rot_noise_rad)
            q = quat_from_pitch_roll(pitch, roll)
            events.append((t, 0, [str(t), "ROT", *map(fmt, q), "", ""]))
            t += ROT_PERIOD_NS

        t = ACC_PHASE_NS
        while t <= end:
            pitch, roll = self._pose_at(t)
            u = up_vector(pitch, roll)
            ex = self._extra_accel(t)
            a = [G * u[i] + ex[i] + rng.gauss(0, self.acc_noise) for i in range(3)]
            events.append((t, 1, [str(t), "ACC", *map(fmt, a), "", "", ""]))
            t += ACC_PERIOD_NS

        for t, action, arg in self._ui:
            events.append((t, 2, [str(t), "UI", action, arg, "", "", "", ""]))
        for t, text in self._notes:
            events.append((t, 3, [str(t), "NOTE", text, "", "", "", "", ""]))

        events.sort(key=lambda e: (e[0], e[1]))
        return [e[2] for e in events]

    def render(self) -> str:
        lines = [
            "# wrisflick-trace v1",
            "# source=synthetic",
            "# device=generator",
            "# rot_source=synthetic",
            "# wrist=left",
            "# crown=right",
            *([f"# display_rotation={self.display_rotation}"] if self.display_rotation else []),
            f"# seed={self.seed}",
            f"# description={self.description}",
            "t_ns,kind,v0,v1,v2,v3,v4,v5",
        ]
        lines += [",".join(r) for r in self.rows()]
        return "\n".join(lines) + "\n"


def _ns(seconds: float) -> int:
    return int(round(seconds * 1e9))
