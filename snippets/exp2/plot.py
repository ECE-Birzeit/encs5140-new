#!/usr/bin/env python3
"""Experiment 2 dashboard: a live plot of the "raw,average" lines the LaunchPad sends.

Install once:  pip install pyserial matplotlib
Run:           python plot.py COM5            (Windows; see Device Manager for the number)
               python plot.py /dev/cu.usbmodem0E2...    (macOS: the cu. name; tty. can hang)
Options:       --fs 500      the sampling rate in the firmware (FS_HZ)
               --seconds 1   how much history to show
"""
import argparse
from collections import deque


def parse_line(line):
    """'1234,1200' -> (1234, 1200). Anything else (a half line, noise) -> None."""
    parts = line.strip().split(",")
    if len(parts) != 2 or not all(p.isdigit() for p in parts):
        return None
    return int(parts[0]), int(parts[1])


def frequency(values, fs):
    """Estimate the main frequency from upward crossings of the mean, in Hz."""
    if len(values) < 3:
        return 0.0
    mean = sum(values) / len(values)
    crossings = [i for i in range(1, len(values))
                 if values[i - 1] < mean <= values[i]]
    if len(crossings) < 2:
        return 0.0
    periods = (crossings[-1] - crossings[0]) / (len(crossings) - 1)   # in samples
    return fs / periods


def peak_to_peak(values):
    return max(values) - min(values) if values else 0


def main():
    import serial                      # pyserial
    import matplotlib.pyplot as plt
    from matplotlib.animation import FuncAnimation

    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("port")
    ap.add_argument("--fs", type=float, default=500)
    ap.add_argument("--seconds", type=float, default=1)
    args = ap.parse_args()

    n = int(args.fs * args.seconds)
    raw, avg = deque(maxlen=n), deque(maxlen=n)
    link = serial.Serial(args.port, 115200, timeout=0)
    pending = ""

    fig, ax = plt.subplots(figsize=(10, 5))
    raw_line, = ax.plot([], [], label="raw", linewidth=1)
    avg_line, = ax.plot([], [], label="moving average", linewidth=2)
    ax.set_xlim(0, args.seconds * 1000)
    ax.set_ylim(0, 4095)
    ax.set_xlabel("time (ms)")
    ax.set_ylabel("ADC reading (0 to 4095)")
    ax.legend(loc="upper right")
    readout = ax.text(0.01, 0.97, "", transform=ax.transAxes, va="top", family="monospace")

    def update(_frame):
        nonlocal pending
        pending += link.read(link.in_waiting or 1).decode("ascii", errors="ignore")
        *lines, pending = pending.split("\n")          # keep the unfinished last line
        for line in lines:
            sample = parse_line(line)
            if sample:
                raw.append(sample[0])
                avg.append(sample[1])
        t = [i * 1000 / args.fs for i in range(len(raw))]
        raw_line.set_data(t, list(raw))
        avg_line.set_data(t, list(avg))
        readout.set_text(f"f ~ {frequency(list(raw), args.fs):6.1f} Hz   "
                         f"p-p raw {peak_to_peak(raw):4d}   p-p avg {peak_to_peak(avg):4d}")
        return raw_line, avg_line, readout

    _anim = FuncAnimation(fig, update, interval=50, blit=False, cache_frame_data=False)
    plt.show()


if __name__ == "__main__":
    main()
