# OneClick Reminder Legacy - x86

Qualification builds for Windows XP and Windows 7 tool PCs. Run locally
in the interactive operator session. The feeder reads local logs from
`D:\MachineControl\Winnt\Data\Logfile`.
No Python, PowerShell, .NET, service or DLL installation is required.
This is a reminder, not a machine interlock. It never operates equipment.

## Before deployment

1. On each approved test PC, note the version and service pack from `winver`.
   Optionally run `ReminderProbe.exe` from the build output. Enter `123456789`
   (expect a warning), then `12345678` (expect success). The probe alone
   does not test the full application.
2. Extract one machine ZIP to a short, writable local folder. Keep exactly
   one JSON beside the EXE. Secure this folder because audit logs contain
   operator IDs. Do not run the Python and native reminders together.
3. From that folder run `OneClickReminder.exe --preview`. Check the text,
   focus, screen fit, and topmost behavior at the tool's normal resolution.
   Drag the title bar and try keyboard Move: the popup should stay centered.
   Try a short, nonnumeric and overlong ID, then `00123456`. Confirm should
   close preview and log the test to the `preview` subfolder. No input
   files are opened. Use dummy IDs during qualification.
4. For an offline trial, use a separate extracted copy. Change only
   `logFile.directory` in its JSON to an existing local test directory
   (e.g. `C:\\ReminderTest`). Create the appropriate input file below
   **before** starting `OneClickReminder.exe --demo`. Wait for Listening
   in the tray. Demo reads the configured source and writes under `demo`.
5. Append the event below with a newline. Confirm a popup appears. Append
   again while open: expect two occurrences in one pending reminder. Confirm
   and verify one POPUP and one RESOLVED with the same incident ID in the
   daily log. Append again and check that a new reminder opens.
6. Check file rollover, a temporary disconnect and reconnect, log write
   failure and retry, startup at logon, and a full shift under real load.
   Verify the machine writer is unaffected. Test against the approved
   storage location with the operator's existing permissions. Do not weaken
   network policy, store credentials in JSON or replace system DLLs.

## Inputs

- Special Material Manager: `SpecialMaterialManagerAUTOLOG_20261223000001.LOG`
  (14 digits). Event: `Set event 'Feeder Loaded (1011)'`
- Screen printer: `EVENT.DAT`. Event: `Screen unloaded`

Only the supplied single-instruction, WWID-required profiles are supported.
Keep the supplied file pattern, feeder regex and ISO-8859-1 encoding.
JSON is UTF-8, under 16 KiB. Use short text, an ASCII event substring,
and doubled backslashes for paths. The native dialog bolds the whole
instruction if it contains paired `<b>` tags. It requires a fresh eight-digit
ID per acknowledgement; no autofill, checklists or automation. The existing
debug ID records a dismissal, not an operator resolution.

The reader polls every 500 ms (`pollIntervalMs`: 100-60000), by latest name
or `selectLatestBy: "lastWrite"`. Matching ignores ASCII case and waits for
newline. Existing bytes at the first successful open are skipped unless
`readExisting` is true. A new latest file, replacement or observed truncation
starts at zero. Errors retry; check tray status for Windows error codes.
Lines over 65536 bytes block monitoring until the file is corrected or rotated.
Data rotated away between polls, during downtime, or before the first open
can be missed. Pending state is in memory; check for unmatched POPUP records
after an abrupt shutdown. Audit write failures leave the ID and popup for retry.

## Local operation after qualification

Run `OneClickReminder.exe` without flags. Verify Listening via the tray.
Double-click the tray icon to reopen a pending reminder or see status;
right-click for status or Exit. A production reminder must be acknowledged
before exiting. Daily UTF-8 `oneclick-reminder-YYYY-MM-DD.log` files are
written beside the EXE. Use a single installation per operator session.

Optional: run `Startup.vbs` from the final folder and confirm to install
a current-user Startup shortcut. Run it again before moving or removing the
folder to remove that shortcut. If Windows Script Host is disabled, use a
normal shortcut in the user's Startup folder instead. Keep this for immediate
logon startup; the scheduled check below runs separately.

## Install the 30-minute check (XP / Windows 7)

1. Exit the old reminder from the tray after acknowledging any pending popup.
   Keep the local JSON settings and audit files. Replace the EXE and put
   `InstallCheck.exe` beside it in the permanent installation folder.
2. Start the new reminder. As the actual operator, run `InstallCheck.exe`
   once and confirm the displayed account and path. The Task Scheduler
   service must be running and the account needs permission to create tasks.
   The installer uses Task Scheduler 1.0, stores no password, and verifies
   the saved daily trigger. It does not replace an existing task.
3. In XP Control Panel > Scheduled Tasks, open **OneClick Reminder Legacy
   Check**. The task runs `OneClickReminder.exe --check` at :00 and :30
   every hour while this user is logged on. Right-click Run to test now.
   Check the daily log for `Check: listening` and Last Result 0. No
   additional reminder or confirmation dialog should appear.
4. On a test station, exit the reminder while idle, then run the task again.
   Verify one tray icon and `Check: restarted and listening`. Check again
   after the next half-hour boundary. Preview and demo are not production.

The check tests the dialog response and requires a completed log poll in
the last two minutes. Last Result 2 means log access is retrying, 3 means
no responsive monitor or recent poll, 4 means inspection or launch failed,
and 5 means the check could not write its audit record. Investigate nonzero
results. An existing hung process is not killed: doing so could discard a
pending acknowledgement. A missing process is restarted, but input logged
while it was down is skipped by default.

Disable or delete the task before maintenance, otherwise Exit is temporary.
To move the installation, remove its old task and Startup shortcut first,
then reinstall both from the new folder.

## Developer build

Keep this repository beside `Tool-OneClick-Reminder` for the two source
profiles. On modern x64 Windows with Python 3.13 and pip, run:

```bat
python -m pip install --target .tools -r requirements-build.txt
build.cmd
```

Zig's Clang, MinGW headers and LLVM linker produce native x86 binaries
without a C++ runtime. `verify.py` checks PE32 GUI, OS/subsystem 5.1,
named import allowlists and the dialog resource. `package.py` runs the
native test harness on temporary local logs, then packages the EXE and
JSON under `out`. It overrides only the feeder log directory for local use.
These checks do not certify an XP or
Windows 7 image. Qualify both machines before production use.
