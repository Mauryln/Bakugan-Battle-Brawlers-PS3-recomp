"""Upload catalog mods to Backblaze B2, verify public downloads and sync catalog.json."""
import argparse
import base64
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
KEY_FILE = Path(os.environ.get("B2_KEY_FILE", r"C:\Users\Varelis\Proyects\ps3recomp\keys\BlackBlaze\Key.txt"))
BUCKET_ID = "3a9698c8da01ab27ac2a0314"
BUCKET_NAME = "recomp-storage"
DOWNLOAD_BASE = "https://f005.backblazeb2.com/file"
MODS_REPO = "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods.git"
SEARCH_DIRS = (
    ROOT / "dist",
    ROOT / "dist/mods",
    ROOT / "dist/anime_cards",
    ROOT / "dist/themes",
    ROOT / "diagnostics/ds-music-release",
    ROOT / "diagnostics/challenge-1.1",
)
LARGE_THRESHOLD = 100 * 1024 * 1024
PART_SIZE = 100 * 1024 * 1024


def load_key():
    lines = [l.strip() for l in KEY_FILE.read_text(encoding="utf-8").splitlines() if l.strip()]
    key_id = next(l for l in lines if l.startswith("005"))
    app_key = next(l for l in lines if l.startswith("K0"))
    return key_id, app_key


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def sha1_file(path: Path) -> str:
    h = hashlib.sha1()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


class B2:
    def __init__(self, key_id, app_key):
        basic = base64.b64encode(f"{key_id}:{app_key}".encode()).decode()
        req = urllib.request.Request(
            "https://api.backblazeb2.com/b2api/v1/b2_authorize_account",
            headers={"Authorization": f"Basic {basic}"},
        )
        auth = json.load(urllib.request.urlopen(req, timeout=30))
        self.api = auth["apiUrl"]
        self.token = auth["authorizationToken"]
        self.account_id = auth["accountId"]

    def post(self, path, payload):
        req = urllib.request.Request(
            self.api + path,
            data=json.dumps(payload).encode(),
            headers={"Authorization": self.token, "Content-Type": "application/json"},
        )
        return json.load(urllib.request.urlopen(req, timeout=60))

    def list_versions(self, prefix):
        versions = []
        start = None
        while True:
            payload = {"bucketId": BUCKET_ID, "prefix": prefix, "maxFileCount": 1000}
            if start:
                payload["startFileName"] = start
            res = self.post("/b2api/v2/b2_list_file_versions", payload)
            versions.extend(res.get("files", []))
            start = res.get("nextFileName")
            if not start:
                return versions

    def delete_version(self, file_name, file_id):
        self.post("/b2api/v2/b2_delete_file_version", {"fileName": file_name, "fileId": file_id})

    def upload(self, path: Path, object_name: str):
        size = path.stat().st_size
        if size <= LARGE_THRESHOLD:
            up = self.post("/b2api/v2/b2_get_upload_url", {"bucketId": BUCKET_ID})
            with path.open("rb") as f:
                data = f.read()
            headers = {
                "Authorization": up["authorizationToken"],
                "X-Bz-File-Name": urllib.parse.quote(object_name),
                "Content-Type": "application/zip",
                "X-Bz-Content-Sha1": hashlib.sha1(data).hexdigest(),
                "Content-Length": str(len(data)),
            }
            req = urllib.request.Request(up["uploadUrl"], data=data, headers=headers)
            res = json.load(urllib.request.urlopen(req, timeout=600))
            return {"fileId": res["fileId"], "size": size}

        started = self.post(
            "/b2api/v2/b2_start_large_file",
            {"bucketId": BUCKET_ID, "fileName": object_name, "contentType": "application/zip"},
        )
        file_id = started["fileId"]
        part_sha1s = []
        with path.open("rb") as f:
            part_number = 1
            while True:
                chunk = f.read(PART_SIZE)
                if not chunk:
                    break
                part_url = self.post("/b2api/v2/b2_get_upload_part_url", {"fileId": file_id})
                headers = {
                    "Authorization": part_url["authorizationToken"],
                    "X-Bz-Part-Number": str(part_number),
                    "X-Bz-Content-Sha1": hashlib.sha1(chunk).hexdigest(),
                    "Content-Length": str(len(chunk)),
                }
                req = urllib.request.Request(part_url["uploadUrl"], data=chunk, headers=headers)
                res = json.load(urllib.request.urlopen(req, timeout=600))
                part_sha1s.append(res["contentSha1"])
                print(f"  part {part_number} ok ({len(chunk)} bytes)", flush=True)
                part_number += 1
        self.post(
            "/b2api/v2/b2_finish_large_file",
            {"fileId": file_id, "partSha1Array": part_sha1s},
        )
        return {"fileId": file_id, "size": size}

    def list_names(self, prefix):
        res = self.post(
            "/b2api/v2/b2_list_file_names",
            {"bucketId": BUCKET_ID, "prefix": prefix, "maxFileCount": 1000},
        )
        return res.get("files", [])


def public_url(object_name):
    return f"{DOWNLOAD_BASE}/{BUCKET_NAME}/{object_name}"


def verify_public(object_name, expected_sha256, expected_size):
    url = public_url(object_name)
    h = hashlib.sha256()
    size = 0
    for attempt in range(3):
        try:
            with urllib.request.urlopen(url, timeout=600) as r:
                if r.status != 200:
                    raise RuntimeError(f"HTTP {r.status}")
                ctype = r.headers.get("Content-Type", "")
                if "zip" not in ctype and "octet-stream" not in ctype:
                    raise RuntimeError(f"unexpected Content-Type {ctype!r}")
                while True:
                    chunk = r.read(1024 * 1024)
                    if not chunk:
                        break
                    h.update(chunk)
                    size += len(chunk)
            break
        except Exception as exc:
            if attempt == 2:
                raise RuntimeError(f"public download failed for {object_name}: {exc}") from exc
            time.sleep(2)
    actual = h.hexdigest()
    if size != expected_size or actual != expected_sha256:
        raise RuntimeError(
            f"public verification mismatch for {object_name}: size {size}/{expected_size}, sha {actual}/{expected_sha256}"
        )
    return url


def find_zip(filename, extra):
    if filename in extra:
        return extra[filename]
    for base in SEARCH_DIRS:
        candidate = base / filename
        if candidate.is_file():
            return candidate
    for base in SEARCH_DIRS:
        for candidate in base.rglob(filename):
            if candidate.is_file():
                return candidate
    return None


def object_name_for(entry, filename):
    return f"mods/{entry['id']}/{entry['version']}/{filename}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--catalog", type=Path, default=ROOT / "tools/mods_catalog.json")
    parser.add_argument("--zip", action="append", default=[], help="id=path override")
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--verify-only", action="store_true")
    parser.add_argument("--prune", action="store_true")
    parser.add_argument("--sync-github", action="store_true")
    parser.add_argument("--only", action="append", default=[])
    args = parser.parse_args()

    catalog = json.loads(args.catalog.read_text(encoding="utf-8"))
    extra_zips = {}
    for item in args.zip:
        if "=" not in item:
            raise SystemExit(f"bad --zip {item}")
        key, value = item.split("=", 1)
        extra_zips[Path(value).name] = Path(value)

    b2 = B2(*load_key())
    only = set(args.only)
    current_objects = {}
    for entry in catalog["mods"]:
        mod_id = entry.get("id", "")
        if only and mod_id not in only:
            continue
        url = entry.get("url", "")
        if not entry.get("version"):
            continue
        filename = entry.get("filename")
        if not filename:
            if url:
                filename = url.rsplit("/", 1)[-1]
            else:
                raise SystemExit(f"missing filename for B2-only mod {mod_id}")
        entry["filename"] = filename
        src = find_zip(filename, extra_zips)
        if not src:
            raise SystemExit(f"missing local zip for {mod_id}: {filename}")
        digest = sha256_file(src)
        if entry.get("sha256") and digest != entry["sha256"].lower():
            raise SystemExit(f"sha256 mismatch for {mod_id}: {digest} != {entry['sha256']}")
        entry["sha256"] = digest
        object_name = object_name_for(entry, filename)
        current_objects[mod_id] = object_name
        entry["b2_url"] = public_url(object_name)
        size = src.stat().st_size
        print(f"{mod_id} v{entry['version']} {filename} ({size} bytes)", flush=True)

        existing = [f for f in b2.list_names(object_name) if f["fileName"] == object_name and f["contentLength"] == size]
        if existing and args.verify_only:
            pass
        elif not args.dry_run and not args.verify_only:
            if existing:
                print("  exists in bucket, verifying public copy", flush=True)
            else:
                print("  uploading to B2", flush=True)
                res = b2.upload(src, object_name)
                print(f"  uploaded fileId={res['fileId']}", flush=True)
        if not args.dry_run:
            url = verify_public(object_name, digest, size)
            print(f"  public OK {url}", flush=True)

    args.catalog.write_text(json.dumps(catalog, ensure_ascii=False, indent=4) + "\n", encoding="utf-8")

    if args.prune and not args.dry_run:
        all_versions = b2.list_versions("mods/")
        removed = 0
        by_mod = {}
        for v in all_versions:
            parts = v["fileName"].split("/")
            if len(parts) >= 3 and parts[0] == "mods":
                by_mod.setdefault(parts[1], []).append(v)
        for mod_id, versions in by_mod.items():
            keep_name = current_objects.get(mod_id)
            if not keep_name:
                continue
            current = [v for v in versions if v["fileName"] == keep_name]
            keep = max(current, key=lambda v: v["uploadTimestamp"]) if current else None
            for v in versions:
                if keep and v["fileId"] == keep["fileId"]:
                    continue
                print(f"  prune {v['fileName']} fileId={v['fileId']}", flush=True)
                b2.delete_version(v["fileName"], v["fileId"])
                removed += 1
        print(f"prune removed {removed} old object(s)")

    if args.sync_github:
        if args.dry_run:
            print("dry-run: skipping GitHub sync")
            return
        tmp = Path(tempfile.mkdtemp(prefix="bakugan-mods-"))
        try:
            env = os.environ.copy()
            env["GIT_TERMINAL_PROMPT"] = "0"
            subprocess.run(["git", "clone", "--depth", "1", MODS_REPO, str(tmp / "repo")], check=True, env=env)
            repo = tmp / "repo"
            target = repo / "catalog.json"
            target.write_text(args.catalog.read_text(encoding="utf-8"), encoding="utf-8")
            subprocess.run(["git", "-C", str(repo), "add", "catalog.json"], check=True, env=env)
            diff = subprocess.run(["git", "-C", str(repo), "diff", "--cached", "--quiet"], env=env)
            if diff.returncode == 0:
                print("GitHub catalog already up to date")
                return
            subprocess.run(
                ["git", "-C", str(repo), "-c", "user.name=Bakugan Recomp", "-c", "user.email=recomp@users.noreply.github.com",
                 "commit", "-m", "Publish mods catalog with Backblaze B2 mirror URLs"],
                check=True, env=env,
            )
            subprocess.run(["git", "-C", str(repo), "push", "origin", "HEAD:main"], check=True, env=env)
            print("GitHub catalog updated")
        finally:
            shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()
