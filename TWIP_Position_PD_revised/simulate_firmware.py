"""Reproduce the SLX plant with the firmware's sampled fuzzy controller."""

import argparse
import csv
import ctypes
import json
import math
import os
from pathlib import Path
import random
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from zipfile import ZipFile


HERE = Path(__file__).resolve().parent
FIRMWARE = HERE.parent / "XE_CAN_BANG"
CONFIG = FIRMWARE / "Core/Inc/robot_config.h"


def defines(path):
    return {
        name: float(value)
        for name, value in re.findall(
            r"^#define +([A-Z][A-Z_0-9]+) +(-?[0-9.]+)[fU]?\s*$",
            path.read_text(), re.MULTILINE
        )
    }


def load_plant():
    with ZipFile(HERE / "TWIN_FuzzyPD.slx") as model:
        chart = ET.fromstring(model.read("simulink/stateflow/chart_12.xml"))
    script = chart.find(".//P[@Name='script']").text
    values = dict(re.findall(r"^ *(\w+) *= *([0-9.]+) *;", script, re.MULTILINE))
    return {name: float(values[name]) for name in
            ("M", "Mw", "R", "l", "Ip", "Ra", "Kt", "Kb", "N", "eta", "g", "bx", "btheta")}


def compile_controller(directory, vcvars):
    inc = FIRMWARE / "Core/Inc"
    src = FIRMWARE / "Core/Src/fuzzy_pd.c"
    if os.name == "nt":
        output = directory / "fuzzy.dll"
        exports = [f"/EXPORT:{name}" for name in
                   ("FuzzyPd_Position", "FuzzyPd_Balance", "FuzzyPd_Smooth")]
        command = ["cl", "/nologo", "/O2", "/LD", f"/I{inc}", str(src),
                   "/link", f"/OUT:{output}", *exports]
        if vcvars:
            batch = directory / "build.cmd"
            batch.write_text(
                '@call "' + str(vcvars) + '" >nul || exit /b 1\n@'
                + subprocess.list2cmdline(command) + "\n", encoding="utf-8",
            )
            command = ["cmd", "/c", str(batch)]
    else:
        output = directory / "fuzzy.so"
        command = [os.environ.get("CC", "cc"), "-O2", "-shared", "-fPIC",
                   "-I", str(inc), str(src), "-o", str(output)]
    completed = subprocess.run(command, cwd=directory, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True, errors="replace")
    if completed.returncode:
        raise RuntimeError(completed.stdout)
    library = ctypes.CDLL(str(output))
    for name, arity in (("FuzzyPd_Position", 2), ("FuzzyPd_Balance", 2), ("FuzzyPd_Smooth", 4)):
        function = getattr(library, name)
        function.argtypes = (ctypes.c_float,) * arity
        function.restype = ctypes.c_float
    return library


def clamp(value, limit):
    return max(-limit, min(limit, value))


def plant_derivative(state, volts, plant):
    _, speed, pitch, omega = state
    m, mw, r, length = (plant[k] for k in ("M", "Mw", "R", "l"))
    mt, jt = m + 1.5 * mw, plant["Ip"] + m * length**2
    k1 = 2 * plant["eta"] * plant["N"] * plant["Kt"] / plant["Ra"]
    k2 = k1 * plant["N"] * plant["Kb"]
    torque = k1 * volts - k2 * (speed / r - omega)
    coupling = m * length * math.cos(pitch)
    f1 = m * length * omega**2 * math.sin(pitch) + torque / r - plant["bx"] * speed
    f2 = m * plant["g"] * length * math.sin(pitch) - torque - plant["btheta"] * omega
    determinant = mt * jt - coupling**2
    return (speed, (jt * f1 - coupling * f2) / determinant,
            omega, (mt * f2 - coupling * f1) / determinant)


def integrate(state, volts, plant, h):
    slope = plant_derivative(state, volts, plant)
    midpoint = tuple(x + 0.5 * h * dx for x, dx in zip(state, slope))
    return tuple(x + h * dx for x, dx in zip(state, plant_derivative(midpoint, volts, plant)))


def simulate(fuzzy, config, plant, case, smoothing):
    ref_tau, duty_tau, rate_tau = smoothing
    dt = config["sample_s"]
    outer_dt = config["position_s"]
    outer_samples = round(outer_dt / dt)
    substeps = round(dt / 0.001)
    x = (0., 0., math.radians(case["angle"]), 0.)
    pitch = x[2]
    speed = reference = ref_speed = pitch_ref = requested_pitch = duty = rate = 0.
    position = 0.
    previous_position = 0.
    goal = 0.
    rng = random.Random(41)
    quantization = 2 * math.pi * config["LEFT_RADIUS_M"] / config["LEFT_COUNTS_PER_REV"]
    rows = []
    fallen = False
    for sample in range(int(case["duration"] / dt) + 1):
        time = sample * dt
        if time >= 1.:
            goal = case["move"]
        angular_velocity = x[3] + math.radians(rng.gauss(0., case["gyro_noise"]))
        accel_pitch = x[2] + math.radians(rng.gauss(0., case["accel_noise"]))
        pitch += dt * angular_velocity
        pitch += dt / (0.35 + dt) * (accel_pitch - pitch)
        fallen |= abs(pitch) >= config["FALL_PITCH_RAD"]
        if not fallen:
            position = round(x[0] / quantization) * quantization
            speed += dt / (0.04 + dt) * ((position - previous_position) / dt - speed)
            previous_position = position
            if sample > 0 and sample % outer_samples == 0:
                remaining = goal - reference
                acceleration = config["REFERENCE_ACCEL_MPS2"]
                wanted_speed = math.copysign(min(config["REFERENCE_SPEED_MPS"],
                                                 math.sqrt(2 * acceleration * abs(remaining))), remaining)
                ref_speed += clamp(wanted_speed - ref_speed, acceleration * outer_dt)
                step = ref_speed * outer_dt
                if (remaining >= 0 and step >= remaining) or (remaining <= 0 and step <= remaining):
                    reference, ref_speed = goal, 0.
                else:
                    reference += step
                requested_pitch = clamp(config["POSITION_OUTPUT_GAIN"] * fuzzy.FuzzyPd_Position(
                    config["POSITION_ERROR_GAIN"] * (reference - position),
                    config["POSITION_RATE_GAIN"] * speed), config["MAX_PITCH_REFERENCE_RAD"])
            pitch_ref = (fuzzy.FuzzyPd_Smooth(pitch_ref, requested_pitch, dt, ref_tau)
                         if ref_tau else requested_pitch)
            rate = (fuzzy.FuzzyPd_Smooth(rate, angular_velocity, dt, rate_tau)
                    if rate_tau else angular_velocity)
            requested_volts = config["ANGLE_OUTPUT_GAIN"] * fuzzy.FuzzyPd_Balance(
                config["ANGLE_ERROR_GAIN"] * (pitch_ref - pitch),
                config["ANGLE_RATE_GAIN"] * rate)
            wanted_duty = clamp(clamp(requested_volts, 12.) / config["BUS_V"], config["MAX_DUTY"])
            duty = (fuzzy.FuzzyPd_Smooth(duty, wanted_duty, dt, duty_tau)
                    if duty_tau else wanted_duty)
        else:
            duty = 0.
        rows.append((time, *x, pitch_ref, duty, goal))
        if fallen or sample * dt >= case["duration"]:
            break
        delivered = math.copysign(max(0., abs(duty) - case.get("deadband", 0.)), duty)
        volts = config["BUS_V"] * case.get("motor_scale", 1.) * delivered
        for _ in range(substeps):
            x = integrate(x, volts, plant, dt / substeps)
    return rows, fallen


def metrics(rows, fallen, case, dt):
    peak = max(abs(math.degrees(row[3])) for row in rows)
    changes = [abs(b[6] - a[6]) for a, b in zip(rows, rows[1:])]
    first = 1. if case["move"] else 0.
    outside = [row[0] for row in rows if row[0] >= first and
               (abs(row[1] - case["move"]) > 0.005 if case["move"]
                else abs(math.degrees(row[3])) > 0.5)]
    settle = (max(outside) + dt - first) if outside else 0.
    return {
        "fallen": fallen,
        "peak_angle_deg": round(peak, 3),
        "final_position_mm": round(rows[-1][1] * 1000, 2),
        "settling_s": None if fallen or settle + first > rows[-1][0] else round(settle, 3),
        "duty_variation_pct_points": round(100 * sum(changes), 2),
        "max_duty_step_pct_points": round(100 * max(changes, default=0.), 3),
        "rms_duty_step_pct_points": round(
            100 * math.sqrt(sum(step**2 for step in changes) / max(1, len(changes))), 3),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vcvars", type=Path, help="Path to vcvars64.bat for MSVC")
    parser.add_argument("--output", type=Path, default=HERE / "results")
    parser.add_argument("--sweep", action="store_true")
    args = parser.parse_args()
    config = {key.removeprefix("ROBOT_"): value for key, value in defines(CONFIG).items()}
    config["sample_s"] = defines(FIRMWARE / "Core/Src/bringup.c")["SAMPLE_INTERVAL_MS"] / 1000
    config["position_s"] = defines(FIRMWARE / "Core/Src/robot.c")["POSITION_PERIOD_MS"] / 1000
    plant = load_plant()
    plant["R"] = config["LEFT_RADIUS_M"]
    cases = {
        "tilt_4deg": dict(angle=4., move=0., duration=12., gyro_noise=0.20, accel_noise=0.04),
        "tilt_minus_4deg": dict(angle=-4., move=0., duration=12., gyro_noise=0.20, accel_noise=0.04),
        "move_200mm": dict(angle=0., move=0.20, duration=15., gyro_noise=0.20, accel_noise=0.04),
        "hold_with_noise": dict(angle=0., move=0., duration=12., gyro_noise=0.35, accel_noise=0.07),
        "tilt_weak_motor": dict(angle=4., move=0., duration=12., gyro_noise=0.20,
                                accel_noise=0.04, motor_scale=0.70, deadband=0.03),
    }
    smoothed = tuple(config[key] for key in
                     ("PITCH_REFERENCE_TAU_S", "DUTY_TAU_S", "ANGLE_RATE_TAU_S"))
    comparison = {"original": (0., 0., 0.), "smoothed": smoothed}
    results = {"plant": plant, "sample_s": config["sample_s"], "position_s": config["position_s"],
               "duty_limit": config["MAX_DUTY"], "cases": cases, "metrics": {}}
    if args.sweep:
        comparison.update({
            f"sweep_{a:g}_{b:g}_{c:g}": (a, b, c) for a in (0., 0.02, 0.04, 0.06)
            for b in (0., 0.005, 0.01) for c in (0., 0.01) if a or b or c
        })
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="twip-sim-") as work:
        fuzzy = compile_controller(Path(work), args.vcvars)
        try:
            with (args.output / "traces.csv").open("w", newline="", encoding="utf-8") as stream:
                writer = csv.writer(stream)
                writer.writerow(("case", "controller", "time_s", "position_m", "speed_mps",
                                 "pitch_rad", "gyro_rad_s", "pitch_ref_rad", "duty", "target_m"))
                for name, taus in comparison.items():
                    summary = {}
                    for key, case in cases.items():
                        rows, fallen = simulate(fuzzy, config, plant, case, taus)
                        summary[key] = metrics(rows, fallen, case, config["sample_s"])
                        if name in ("original", "smoothed"):
                            writer.writerows((key, name, *row) for row in rows)
                    results["metrics"][name] = {"time_constants_s": taus, "outcomes": summary}
                    if name in ("original", "smoothed"):
                        print(name, json.dumps(summary))
        finally:
            # Release the Windows DLL before TemporaryDirectory removes it.
            if os.name == "nt":
                ctypes.windll.kernel32.FreeLibrary(ctypes.c_void_p(fuzzy._handle))
    (args.output / "metrics.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
