#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Print a small, allowlisted diagnostic excerpt from a Peanuts Native run log."""

import argparse
from contextlib import nullcontext
import re
import sys
from pathlib import Path

EVENTS = frozenset("""
    queue sample incident cp submit history-busy kgsl end-incident detail
    device-destroy
""".split())
OPS = frozenset("""
    slow-submit semaphore fences submit bind timestamp timestamp-read kgsl-wait
    reset-read gpu-reset map map-placed sync submit-storage GPUOBJ_ALLOC GPUMEM_ALLOC_ID
""".split())
FIELDS = frozenset("""
    t_ms schema level ctx flags nxnative runlog history slow_ms submit ts ib us
    sys gmem draws oq barriers skipped target result errno phase matched
    attachments bw back age_us offset sync waits signals consumed retired
    queued value submits passes report window_cmds max_us max_ib
    submit_33ms sem_33ms sem_67ms fence_33ms fence_67ms
""".split())
NUMBER = re.compile(r"(?:-?[0-9]{1,20}|0x[0-9a-f]{1,8})")
EXTRA = {
    "pass": re.compile(r"[0-9]{1,10}(?:\.\.[0-9]{1,10})?"),
    "read_errno": re.compile(r"[0-9]{1,4}/[0-9]{1,4}/[0-9]{1,4}"),
    "size": re.compile(r"[0-9]{1,10}x[0-9]{1,10}"),
}
# Peanuts' short driver label can be truncated. Keep the known package
# suffix from the launch request, leaving the private app directory out.
DRIVER = re.compile(
    r"^\[nxlaunch\] env DM_VK_DRIVER=/[^\r\n]*/gpu_drivers/"
    r"Turnip_Duo_v(15\.(?:1|2(?:\.1|-bot(?:log|fix|depth|probe|sync))?|3|4(?:\.1)?))$"
)
LOG_PREFIXES = tuple(
    f"[TurnipDuo] v={version} " for version in ("15.2", "15.2.1", "15.3", "15.4", "15.4.1")
)
APP = re.compile(
    r"^\[dm\] \[RED\] vk: GPU (stall|hang|error): ", re.ASCII
)
HANG = re.compile(
    r"^no progress; fence ([0-9]+) not reached in ([0-9]+(?:\.[0-9]+)?) s "
    r"\(the timeline at ([0-9]+), ([0-9]+) handed to the queue"
)
STALL = re.compile(
    r"^slot ([0-9]+) \(frame ([0-9]+)\): ([0-9]+) of ([0-9]+) parts have a result"
)
DEVICE_LOST = re.compile(
    r"^the present's submission returned -4 \(the device is lost\); "
    r"fence ([0-9]+) not reached in ([0-9]+(?:\.[0-9]+)?) s "
    r"\(the timeline at ([0-9]+), ([0-9]+) handed to the queue"
)
RECORDING = re.compile(
    r"^the submission being recorded \(frame ([0-9]+)\) had handed "
    r"([0-9]+) parts to the queue, ([0-9]+) of them seen finished"
)
BATCH = re.compile(
    r"^submission ([0-9]+) \(frame ([0-9]+), queue serial ([0-9]+)\): "
    r"([0-9]+) draws, ([0-9]+) clears / copies, ([0-9]+) skipped"
)


# Keep only the groups below. Peanuts appends unrelated device, file and
# cache information to some lines. Each message covers a different interval.
PACE = re.compile(
    r"^\[dm\] \[vk\] pace up to frame ([0-9]{1,12}) "
    r"\([0-9.]{1,10} s\): [^;\r\n]{0,192}; ([0-9]{1,6}(?:\.[0-9]{1,6})?) fps; "
    r"GPU busy p50/p90 ([0-9]{1,6}(?:\.[0-9]{1,6})?)/([0-9]{1,6}(?:\.[0-9]{1,6})?) ms\b"
)
PIPELINES = re.compile(
    r"^\[dm\] \[nvn\] pipelines up to frame ([0-9]{1,12}): "
    r"[0-9]{1,12} graphics \+ [0-9]{1,12} compute pipelines \(([0-9]{1,12}) failed,"
    r"[^\r\n]{0,2048}?\bdraws skipped waiting ([0-9]{1,16})(?=,|\s|$)"
)
PRESENTATIONS = re.compile(
    r"^\[dm\] \[nvn\] on-screen up to frame ([0-9]{1,12}): "
    r"([0-9]{1,10}) frames, dropped ([0-9]{1,10}) \(discarded ([0-9]{1,10})\), "
    r"p99 ([0-9]{1,6}(?:\.[0-9]{1,6})?) ms\b"
)


def clean_timing(line):
    """Recognize only the fixed Peanuts performance report formats."""
    if line.startswith("[dm] [vk] pace "):
        match = PACE.match(line)
        if match:
            return ("[Peanuts] pace through={} fps={} gpu_p50_ms={} gpu_p90_ms={}"
                    .format(*match.groups()))
    elif line.startswith("[dm] [nvn] pipelines "):
        match = PIPELINES.match(line)
        if match:
            return ("[Peanuts] pipelines through={} failed={} skipped_draws_total={}"
                    .format(*match.groups()))
    elif line.startswith("[dm] [nvn] on-screen "):
        match = PRESENTATIONS.match(line)
        if match:
            return ("[Peanuts] screen through={} frames={} dropped={} discarded={} p99_ms={}"
                    .format(*match.groups()))
    return None


def clean(line):
    """Emit only recognized fields. Never include a path or free-text tail."""
    driver = DRIVER.fullmatch(line.rstrip("\r\n"))
    if driver:
        return "[Peanuts] selected=" + driver[1]
    if line.startswith(LOG_PREFIXES):
        result = ["[TurnipDuo]", line.split(None, 2)[1]]
        event = False
        for word in line.split()[2:]:
            name, sep, value = word.partition("=")
            if not sep:
                continue
            if name == "event" and value in EVENTS:
                event = True
            elif name == "op" and value in OPS:
                pass
            elif name in FIELDS and NUMBER.fullmatch(value):
                pass
            elif name in EXTRA and EXTRA[name].fullmatch(value):
                pass
            else:
                continue
            result.append(word)
        if event:
            return " ".join(result)
    match = APP.match(line)
    if match:
        msg = line[match.end():]
        for pattern, fmt in (
            (STALL, "stall slot={} frame={} completed={}/{}"),
            (HANG, "no-progress fence={} seconds={} reached={} submitted={}"),
            (DEVICE_LOST, "present result=-4 fence={} seconds={} reached={} submitted={}"),
            (RECORDING, "recording frame={} submitted_parts={} finished_parts={}"),
            (BATCH, "submission={} frame={} queue={} draws={} clears_or_copies={} skipped={}"),
        ):
            fields = pattern.match(msg)
            if fields and all(len(g) <= 20 for g in fields.groups()):
                return "[Peanuts] " + fmt.format(*fields.groups())
        if "vkWaitSemaphores -4" in msg:
            return "[Peanuts] vkWaitSemaphores result=-4"
    return None


class Summary:
    """Retain endpoints and up to 48 sanitized submission records per incident."""

    sums = ("window_cmds", "submit_33ms", "sem_33ms", "sem_67ms",
            "fence_33ms", "fence_67ms")

    def __init__(self):
        self.items = {}
        # A report has a bounded history for all queues on this device.
        # Match the consumed timestamp only within that report and context.
        self.recent = {}
        self.open_report = False
        self.samples = 0
        self.windows = 0
        self.incidents = 0
        self.maximum = 0
        self.totals = {name: 0 for name in self.sums}

    def add(self, line):
        # Only pass output from clean() to this method.
        fields = dict(p.split("=", 1) for p in line.split() if "=" in p)
        event = fields.get("event")
        if event in ("incident", "queue", "end-incident", "history-busy"):
            self.recent.clear()
            self.open_report = event == "incident"
        if event == "submit" and self.open_report and len(self.recent) < 48:
            ctx = fields.get("ctx", "")
            ts = fields.get("ts", "")
            if ctx.isdigit() and ts.isdigit():
                self.recent.setdefault((ctx, ts), line)
        if event == "kgsl" and self.open_report:
            # Consumed work that has not retired is useful context. A match
            # alone cannot tell which draw, if any, caused a stalled queue.
            ctx = fields.get("ctx")
            busy = fields.get("consumed")
            done = fields.get("retired", "")
            active = self.recent.get((ctx, busy))
            if (active and fields.get("read_errno") == "0/0/0"
                    and done.isdigit() and 0 < (int(busy) - int(done)) % (1 << 32) < (1 << 31)):
                self.items.setdefault("active-submit", [active, active])[1] = active
            self.open_report = False
            self.recent.clear()
        if line.startswith("[Peanuts] "):
            key = line.split()[1].partition("=")[0]
        elif event in ("queue", "incident", "cp", "kgsl", "detail", "device-destroy"):
            key = event
        else:
            key = None
        if key:
            if key not in self.items:
                self.items[key] = [line, line]
            else:
                self.items[key][1] = line
        if event == "incident":
            self.incidents += 1
        if event == "sample":
            self.samples += 1
        if event in ("sample", "device-destroy"):
            names = (*self.sums, "max_us")
            if all(fields.get(k, "").isdigit() for k in names):
                self.windows += 1
                self.maximum = max(self.maximum, int(fields["max_us"]))
                for name in self.sums:
                    self.totals[name] += int(fields[name])

    def display(self):
        for first, last in self.items.values():
            print(first)
            if first != last:
                print(last)
        print(f"[Excerpt] samples={self.samples} incident_records={self.incidents}")
        if self.windows:
            counts = " ".join(f"{k}={v}" for k, v in self.totals.items())
            print(f"[Reported windows] n={self.windows} max_us={self.maximum} {counts}")
        if "queue" not in self.items:
            print("No driver header. Check the original full run log.", file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="Full game log, Peanuts digest, or - for standard input")
    parser.add_argument("--summary", action="store_true",
                        help="Show the first and last relevant records and totals for reported windows")
    args = parser.parse_args()
    summary = Summary() if args.summary else None
    count = 0
    try:
        source = (nullcontext(sys.stdin) if str(args.log) == "-"
                  else args.log.open("r", encoding="utf-8-sig", errors="replace"))
        with source as stream:
            digest = False
            seen = set()
            for index, line in enumerate(stream):
                if index == 0:
                    line = line.lstrip("\ufeff")
                    digest = line.startswith("== log digest:")
                if digest:
                    # Only consider the small set of structured GPU messages.
                    # Digest headings, groups and the launcher's text are omitted.
                    start = line.find("[dm] [RED] vk: GPU ")
                    if start < 0:
                        continue
                    line = line[start:]
                record = clean(line)
                if summary and not digest and not record:
                    record = clean_timing(line)
                if record:
                    if digest:
                        if record in seen:
                            continue
                        if not seen:
                            print("[Peanuts] digest=1")
                            print("Digest only. Use the full run log for driver markers.",
                                  file=sys.stderr)
                        seen.add(record)
                    if summary:
                        summary.add(record)
                    else:
                        print(record)
                    count += 1
    except OSError:
        print("Cannot open the run log.", file=sys.stderr)
        return 2
    if not count:
        print("No matching records found. Check the game, driver and log type.", file=sys.stderr)
        return 1
    if summary:
        summary.display()
    return 0


if __name__ == "__main__":
    sys.exit(main())
