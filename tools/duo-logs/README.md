# Sharing a Turnip Duo log

Keep the full Peanuts Native run log as soon as the game exits. A digest can identify the stalled frame while omitting every driver record. A screenshot of the message alone cannot distinguish a bad frame, a GPU timeout, a device reset or an app exit.

## What to send

1. Note the emulator build, game version, driver, location in the game and the last action you took. Include the approximate time of the failure.
2. Open the failed run in Peanuts Native and save the full log using **Share log**. If the app offers a choice, take the full run log. You can also keep the file and process it locally.
3. On a PC with Python 3, run the command below in the directory containing `extract.py`. Replace `game.log` with the path to the saved file. On Windows, `py -3` also works in place of `python3`.
4. Read the resulting text before sharing it. Send the short summary first. Keep the original file privately in case a more detailed check is useful.

~~~sh
python3 extract.py --summary "game.log" > summary.txt
python3 extract.py "game.log" > details.txt
~~~

Both modes keep only recognized numeric fields and fixed labels. The summary shows the first and last relevant records of each type. The details include the command history. The summary includes a recent submission when KGSL reports its timestamp as consumed but still pending on the same context. It ignores failed timestamp reads and keeps incident histories separate. A match can narrow the search even if the kernel log is unavailable. A digest can produce a few emulator records and a warning that driver markers are missing. An empty result or a missing final record does not establish that the driver completed normally.

Avoid publishing complete emulator logs, private file paths, saves or kernel dumps. If the game dropped frames, a short clip and an exact scene description are often more useful than an entire play session.

## If you did not use Share log

Peanuts Native 0.2.2.1 and 0.2.3 kept the full run files in its logs folder on our Duo. Check as soon as possible. The app can eventually remove older files. If you already use Android Debug Bridge (ADB) on a trusted PC and that PC can read the app's files, you can get the summary without copying the full file to the PC.

1. Connect the Duo, close the game and use the first two commands below to confirm that one device is available and see the run filenames. They start with a game ID and include the date and time.
2. Choose the file for the failed session. In the last command, replace `GAME-DATE-TIME.log` with that exact filename. On Windows you can use `py -3` in place of `python3`.
3. Check that the selected version and game session make sense. The command displays only the extracted summary. To keep it, redirect the output to a new file.

~~~sh
adb devices
adb shell ls -t /sdcard/Android/data/dev.nxnative.android.peanuts/files/logs/
adb exec-out cat /sdcard/Android/data/dev.nxnative.android.peanuts/files/logs/GAME-DATE-TIME.log | python3 extract.py --summary -
~~~

If ADB cannot read the directory, use the app's export option. When the driver writes to Android's log buffer instead of an emulator file, the following command can recover recent raw records for the driver tag. It can return several runs together. Inspect the records individually and avoid merging their timings. That buffer can roll over or be cleared by restarting the device. It can also be empty when Peanuts has its own full log.

~~~sh
adb logcat -d -v raw -s TurnipDuo:I | python3 extract.py -
~~~

The helper reads a file or standard input. It never contacts ADB or an online service on its own.

## How to read the output

- In summary mode, `pace`, `pipelines` and `screen` show the first and last complete reports available from Peanuts. Each `through` number identifies the last frame in that particular report. The reports run on different schedules. For a GPU stall use `stall frame` to identify the affected frame.
- The GPU times come from Peanuts, in milliseconds. The pipeline count `skipped_draws_total` is cumulative. It counts individual commands skipped while waiting for pipelines. The screen counts `dropped` and `discarded` cover only the displayed interval. A frame can be presented with some of its draws missing.
- The launcher shows the selected package when its path is present. The driver prints its version, such as `v=15.4.1`, on its own lines. Older local builds share the `v=15.2` marker.
- `event=queue` lists the schema, logging level, context ID, whether the engine identified as nxnative, and whether an append-only regular file was available on the emulator's standard error stream.
- `event=sample` appears on the next successful GPU command after about 15 seconds. A clean device shutdown can write the remaining interval as `event=device-destroy`. An interrupted process can lose that interval. Summary totals cover only the intervals present in the file.
- `window_cmds` counts successful KGSL GPU commands including split submissions. `max_us` and `max_ib` are independent maxima for wall time in the driver call and the number of indirect command buffers. `submit_33ms` counts calls of at least 33,333,334 ns.
- `sem_33ms` and `fence_33ms` count host waits between 33,333,334 and 66,666,666 ns. The corresponding `_67ms` counters cover waits of at least 66,666,667 ns. A wait belongs to the interval in which it returned. Timeouts, errors, time away from the CPU and overlapping waits can all affect these values. They cannot be interpreted as dropped frames.
- `event=incident` can indicate a slow operation or an error. For example, Vulkan result 2 is a timeout. Result −4 indicates device loss. Multiple reports can describe one stall. `event=cp` records the last observed command processor marker with an internal pass ID. A stable marker can locate the last observed work but cannot prove which instruction caused the failure. It can represent work from a different queue.
- `event=kgsl` records consumed, retired and queued timestamps. Check `read_errno` before using them. A nonzero value means the corresponding read failed. `event=submit` lists recent accepted commands, newest first. `event=history-busy` means the driver skipped a snapshot to keep a submission thread moving.

Schema 3 adds the incoming cache mode to the existing command processor marker. For a single `event=cp` line, flag `0x800` means the previous CCU state was GMEM, `0x1000` means it was system memory and `0x2000` means the subpass declared color slots. Neither incoming mode bit means the previous state was unknown. The flags on a submission are the union of multiple passes and cannot identify a transition by themselves. Phase `0x20` precedes direct rendering setup and `0x21` follows it. A marker does not establish that earlier work retired.

The driver keeps a ring of 48 accepted GPU commands, with separate budgets for three slow reports, three error reports and 32 shorter details per device. It uses the emulator's open log where possible and otherwise Android logging. It never creates a log directory. A full emulator log may contain unrelated data that the driver did not write.

For developer comparisons, `TU_DUO_LOG=0` disables the diagnostic path. Level 1 omits GPU command markers. Level 2 includes them. The default is level 2 for nxnative and level 1 elsewhere. No property changes are required for normal use.
