import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED

root = Path(__file__).resolve().parent
out = root / "out"
apps = root.parent / "Tool-OneClick-Reminder" / "apps"
feeder = apps / "special-material-manager" / "feeder-loaded.json"
profiles = [feeder,
            apps / "screen-printer" / "DEK_Squeegee_Removal_Reminder.json"]


def test(data, invalid=False):
    with TemporaryDirectory() as tmp:
        folder = Path(tmp)
        (folder / "profile.json").write_bytes(data)
        result = subprocess.run([out / "test.exe"], cwd=folder, timeout=15)
        if result.returncode != (1000 if invalid else 0):
            raise RuntimeError(f"Native test failed: check test.cpp line {result.returncode} (1000 = profile)")
        if not invalid:
            records = "".join(p.read_text(encoding="utf-8") for p in sorted((folder / "records").glob("oneclick-reminder-*.log")))
            if (records.count("POPUP |") != 1 or records.count("RESOLVED | WWID=00123456") != 1
                    or '"Occurrences":3' not in records or not records.endswith("State=OFF\n")):
                raise RuntimeError(f"Incorrect incident grouping or acknowledgement: {records}")


inputs = {path: path.read_bytes() for path in profiles}
feeder_profile = json.loads(inputs[feeder].decode("utf-8-sig"))
feeder_profile["logFile"]["directory"] = r"D:\MachineControl\Winnt\Data\Logfile"
inputs[feeder] = json.dumps(feeder_profile, indent=2).encode()
for path, data in inputs.items():
    test(data)
    profile = json.loads(data.decode("utf-8-sig"))
    profile["logFile"]["readExisting"] = True
    test(json.dumps(profile).encode())
    profile["logFile"]["pollIntervalMs"] = 99
    test(json.dumps(profile).encode(), invalid=True)
    print("PASS: fixed popup, health responses, profile, monitoring, rotation, retry, WWID and audit:", path.name)

for path, data in inputs.items():
    target = out / f"OneClickReminder-{path.parent.name}-legacy-x86.zip"
    with ZipFile(target.with_suffix(".tmp"), "w", ZIP_DEFLATED) as archive:
        archive.write(out / "OneClickReminder.exe", "OneClickReminder.exe")
        archive.write(out / "InstallCheck.exe", "InstallCheck.exe")
        archive.writestr(path.name, data)
        archive.write(root / "Startup.vbs", "Startup.vbs")
        archive.write(root / "README.md", "README.txt")
    target.with_suffix(".tmp").replace(target)
    print(target)
