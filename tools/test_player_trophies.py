"""Exercise the trophy HLE and RecompLauncher pipe without booting the game."""

import json
from multiprocessing.connection import Listener
import os
from pathlib import Path
import subprocess
import tempfile
import threading
from uuid import uuid4


def read_messages(listener, messages):
    with listener.accept() as connection:
        chunks = []
        try:
            while True:
                chunks.append(connection.recv_bytes())
        except EOFError:
            messages.extend(json.loads(line) for line in b"".join(chunks).splitlines())


def main():
    exe = Path(__file__).resolve().parent.parent / "bakugan-recomp/build/PlayerTrophyTest.exe"
    for connected in (False, True):
        with tempfile.TemporaryDirectory(prefix="bakugan-player-trophies-") as workspace:
            root = Path(workspace)
            progress = root / "trophies/NPWR00874.json"
            progress.parent.mkdir()
            progress.write_text('{"trophies": [\n  {"id": 7, "timestamp": 1700000000}\n]}\n',
                                encoding="utf-8")
            save = root / "dev_hdd0/home/00000001/savedata/fixture.dat"
            save.parent.mkdir(parents=True)
            save.write_bytes(b"existing savedata")
            env = dict(os.environ, PS3_GAMEDATA_ROOT=workspace, PS3_VERBOSE="0")
            env.pop("RL_SESSION", None)
            env.pop("PAD_REPLAY", None)
            env.pop("BAKUGAN_TEST_PLATINUM", None)
            if connected:
                env["RL_SESSION"] = rf"\\.\pipe\RecompLauncher-{uuid4()}"
                messages = []
                with Listener(env["RL_SESSION"], family="AF_PIPE") as listener:
                    reader = threading.Thread(target=read_messages, args=(listener, messages), daemon=True)
                    reader.start()
                    subprocess.run([exe], env=env, check=True, timeout=15)
                    reader.join(timeout=5)
                    assert not reader.is_alive(), "The trophy channel did not close"
                assert messages[0]["t"] == "hello" and messages[0]["console"] == "ps3"
                assert messages[0]["version"] == "1.5.2.5"
                assert messages[1]["t"] == "save_loaded"
                assert [(m["id"], m.get("earlier", False)) for m in messages[2:]] == [
                    (7, True), (11, False), (26, False)
                ]
            else:
                subprocess.run([exe], env=env, check=True, timeout=15)

            trophies = json.loads(progress.read_text(encoding="utf-8"))["trophies"]
            assert [t["id"] for t in trophies] == [7, 11, 26]
            assert trophies[0]["timestamp"] == 1700000000
            assert all(t["timestamp"] >= trophies[0]["timestamp"] for t in trophies)
            assert save.read_bytes() == b"existing savedata"
            assert not progress.with_suffix(".json.tmp").exists()
            if not connected:
                rows = [json.dumps({"id": i, "timestamp": 1700000000})
                        for i in range(1, 57) if i != 11]
                progress.write_text('{"trophies": [\n' + ",\n".join(rows) + "\n]}\n",
                                    encoding="utf-8")
                env["BAKUGAN_TEST_PLATINUM"] = "1"
                subprocess.run([exe], env=env, check=True, timeout=15)
                trophies = json.loads(progress.read_text(encoding="utf-8"))["trophies"]
                assert [t["id"] for t in trophies] == list(range(57))
    print("PASS: guest trophy registration, atomic persistence, reload, and native launcher events")


if __name__ == "__main__":
    main()
