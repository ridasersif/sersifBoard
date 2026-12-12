#!/usr/bin/env python3
"""
sersif-mkt — Sersif Board Extension Packager & Marketplace Catalog Generator.

Usage:
  python tools/sersif-mkt/sersif_mkt.py pack <extension_dir> [--out <output.srbext>]
  python tools/sersif-mkt/sersif_mkt.py catalog <packages_dir> --base-url <.|https://...> --out <catalog.json> [--revision 1]
"""

import argparse
import hashlib
import json
import re
import zipfile
from datetime import datetime, timezone
from pathlib import Path

VALID_EXT_ID_RE = re.compile(r"^[a-z0-9-]+(\.[a-z0-9-]+)+$")
VALID_PLATFORMS = {
    "universal",
    "win32-x64",
    "win32-arm64",
    "linux-x64",
    "linux-arm64",
    "darwin-x64",
    "darwin-arm64",
}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def strip_query_fragment(entry_ref: str) -> str:
    for sep in ("?", "#"):
        idx = entry_ref.find(sep)
        if idx != -1:
            entry_ref = entry_ref[:idx]
    return entry_ref


def is_safe_relative_path(rel_path: str) -> bool:
    if not rel_path or rel_path.startswith(("/", "\\")):
        return False
    if len(rel_path) >= 2 and rel_path[1] == ":" and rel_path[0].isalpha():
        return False
    if "\\" in rel_path:
        return False
    parts = rel_path.split("/")
    if any(p in ("", ".", "..") for p in parts):
        return False
    return True


def validate_optional_dimension(obj: dict, field: str, ctx: str) -> None:
    if field in obj and obj[field] is not None:
        val = obj[field]
        if not isinstance(val, (int, float)) or isinstance(val, bool) or val <= 0:
            raise SystemExit(f"Error: {ctx}.{field} must be a positive number")


def validate_manifest(manifest: dict, ext_dir: Path | None = None) -> None:
    schema_ver = manifest.get("schemaVersion", 1)
    if schema_ver != 1:
        raise SystemExit(f"Error: unsupported schemaVersion {schema_ver} (expected 1)")

    ext_id = manifest.get("id", "")
    version = manifest.get("version", "")
    platform = manifest.get("targetPlatform", "universal")
    if not isinstance(ext_id, str) or not VALID_EXT_ID_RE.match(ext_id):
        raise SystemExit(f"Error: invalid extension id '{ext_id}' (expected lowercase publisher.name)")
    if not isinstance(version, str) or not version.strip():
        raise SystemExit("Error: extension.json must contain a non-empty 'version'")
    if platform not in VALID_PLATFORMS:
        raise SystemExit(f"Error: unsupported targetPlatform '{platform}'")

    icon = manifest.get("icon", "")
    if icon and not is_safe_relative_path(icon):
        raise SystemExit(f"Error: unsafe relative path in icon: '{icon}'")
    if ext_dir is not None and icon and not (ext_dir / icon).is_file():
        raise SystemExit(f"Error: missing icon file '{icon}' in {ext_dir}")

    for doc_field in ("readme", "changelog"):
        doc_val = manifest.get(doc_field, "")
        if doc_val:
            if not isinstance(doc_val, str) or not is_safe_relative_path(doc_val):
                raise SystemExit(f"Error: unsafe relative path in {doc_field}: '{doc_val}'")
            if ext_dir is not None and not (ext_dir / doc_val).is_file():
                raise SystemExit(f"Error: missing {doc_field} file '{doc_val}' in {ext_dir}")

    contributes = manifest.get("contributes", {})
    if not isinstance(contributes, dict):
        raise SystemExit("Error: 'contributes' must be an object")

    for i, shape in enumerate(contributes.get("shapesMenu", [])):
        if not isinstance(shape, dict):
            raise SystemExit(f"Error: contributes.shapesMenu[{i}] must be an object")
        if not shape.get("id") or not shape.get("label"):
            raise SystemExit(f"Error: contributes.shapesMenu[{i}] must define 'id' and 'label'")
        for path_field in ("icon", "asset"):
            val = shape.get(path_field, "")
            if val and not is_safe_relative_path(val):
                raise SystemExit(f"Error: unsafe path in shapesMenu[{i}].{path_field}: '{val}'")
            if ext_dir is not None and val and not (ext_dir / val).is_file():
                raise SystemExit(f"Error: missing shapesMenu[{i}].{path_field} file '{val}'")
        wv = shape.get("webviewEntry", "")
        if wv:
            wv_rel = strip_query_fragment(wv)
            if not is_safe_relative_path(wv_rel):
                raise SystemExit(f"Error: unsafe path in shapesMenu[{i}].webviewEntry: '{wv}'")
            if ext_dir is not None and not (ext_dir / wv_rel).is_file():
                raise SystemExit(f"Error: missing shapesMenu[{i}].webviewEntry file '{wv_rel}'")
        validate_optional_dimension(shape, "defaultWidth", f"shapesMenu[{i}]")
        validate_optional_dimension(shape, "defaultHeight", f"shapesMenu[{i}]")

    for i, cmd in enumerate(contributes.get("commandPalette", [])):
        if not isinstance(cmd, dict):
            raise SystemExit(f"Error: contributes.commandPalette[{i}] must be an object")
        if not cmd.get("command") or not cmd.get("title"):
            raise SystemExit(f"Error: contributes.commandPalette[{i}] must define 'command' and 'title'")
        wv = cmd.get("webviewEntry", "")
        if wv:
            wv_rel = strip_query_fragment(wv)
            if not is_safe_relative_path(wv_rel):
                raise SystemExit(f"Error: unsafe path in commandPalette[{i}].webviewEntry: '{wv}'")
            if ext_dir is not None and not (ext_dir / wv_rel).is_file():
                raise SystemExit(f"Error: missing commandPalette[{i}].webviewEntry file '{wv_rel}'")
        validate_optional_dimension(cmd, "defaultWidth", f"commandPalette[{i}]")
        validate_optional_dimension(cmd, "defaultHeight", f"commandPalette[{i}]")

    for section in ("toolbarTools", "selectionBarActions", "pdfDockActions", "sidePanels"):
        for i, item in enumerate(contributes.get(section, [])):
            if not isinstance(item, dict):
                raise SystemExit(f"Error: contributes.{section}[{i}] must be an object")
            for path_field in ("icon", "entry"):
                val = item.get(path_field, "")
                if val:
                    rel = strip_query_fragment(val) if path_field == "entry" else val
                    if not is_safe_relative_path(rel):
                        raise SystemExit(f"Error: unsafe path in {section}[{i}].{path_field}: '{val}'")
                    if ext_dir is not None and not (ext_dir / rel).is_file():
                        raise SystemExit(f"Error: missing {section}[{i}].{path_field} file '{rel}'")


def pack_extension(ext_dir: Path, out_path: Path | None) -> Path:
    manifest_path = ext_dir / "extension.json"
    if not manifest_path.is_file():
        raise SystemExit(f"Error: missing extension.json in {ext_dir}")

    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    validate_manifest(manifest, ext_dir)

    if not (ext_dir / "LICENSE.txt").is_file():
        raise SystemExit(f"Error: missing required LICENSE.txt in {ext_dir}")
    if not (ext_dir / "THIRD_PARTY_NOTICES.txt").is_file():
        raise SystemExit(f"Error: missing required THIRD_PARTY_NOTICES.txt in {ext_dir}")

    ext_id = manifest["id"]
    version = manifest["version"]
    platform = manifest.get("targetPlatform", "universal")

    if out_path is None:
        out_path = ext_dir.parent / f"{ext_id}-{version}-{platform}.srbext"
    out_path.parent.mkdir(parents=True, exist_ok=True)

    fixed_dt = (2026, 1, 1, 0, 0, 0)
    with zipfile.ZipFile(out_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for file_path in sorted(ext_dir.rglob("*")):
            if file_path.is_dir() or file_path.is_symlink():
                continue
            rel = file_path.relative_to(ext_dir).as_posix()
            if rel.startswith(".") or "/." in rel:
                continue
            zi = zipfile.ZipInfo(rel, date_time=fixed_dt)
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.external_attr = (0o755 if rel.startswith("bin/") else 0o644) << 16
            zf.writestr(zi, file_path.read_bytes())

    digest = sha256_file(out_path)
    print(f"Packed: {out_path} ({out_path.stat().st_size} bytes)")
    print(f"SHA-256: {digest}")
    return out_path


def _version_sort_key(ver: str) -> tuple:
    parts = []
    for tok in re.split(r"[.\-+_]", ver):
        if tok.isdigit():
            parts.append((0, int(tok), ""))
        else:
            parts.append((1, 0, tok))
    return tuple(parts)


def _copy_package_doc(zf: zipfile.ZipFile, names: set[str], pkg_out_dir: Path, url_prefix: str, ext_id: str,
                      version: str, manifest_val: str, default_name: str) -> str:
    doc_entry = manifest_val or (default_name if default_name in names else "")
    if not doc_entry or not is_safe_relative_path(doc_entry) or doc_entry not in names:
        return ""
    doc_filename = Path(doc_entry).name
    doc_dst = pkg_out_dir / doc_filename
    doc_bytes = zf.read(doc_entry)
    if not doc_dst.exists() or doc_dst.read_bytes() != doc_bytes:
        doc_dst.write_bytes(doc_bytes)
    return f"{url_prefix}packages/{ext_id}/{version}/{doc_filename}"


def build_catalog(pkg_dir: Path, base_url: str, out_path: Path, revision: int) -> None:
    raw_base = base_url.strip()
    is_relative_base = raw_base in ("", ".", "./")
    base_clean = "." if is_relative_base else raw_base.rstrip("/")
    url_prefix = "" if is_relative_base else f"{base_clean}/"

    entries_by_id: dict[str, dict] = {}
    out_root = out_path.parent
    now_iso = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")

    for srbext in sorted(pkg_dir.rglob("*.srbext")):
        with zipfile.ZipFile(srbext, "r") as zf:
            names = set(zf.namelist())
            manifest = json.loads(zf.read("extension.json").decode("utf-8"))
            validate_manifest(manifest, None)
            if "LICENSE.txt" not in names:
                raise SystemExit(f"Error: {srbext} is missing LICENSE.txt")
            if "THIRD_PARTY_NOTICES.txt" not in names:
                raise SystemExit(f"Error: {srbext} is missing THIRD_PARTY_NOTICES.txt")
            unpacked_size = sum(info.file_size for info in zf.infolist())

            ext_id = manifest["id"]
            version = manifest["version"]
            platform = manifest.get("targetPlatform", "universal")

            pkg_out_dir = out_root / "packages" / ext_id / version
            pkg_out_dir.mkdir(parents=True, exist_ok=True)

            # Copy THIRD_PARTY_NOTICES.txt into packages/<extId>/<version>/
            notices_dst = pkg_out_dir / "THIRD_PARTY_NOTICES.txt"
            notices_bytes = zf.read("THIRD_PARTY_NOTICES.txt")
            if not notices_dst.exists() or notices_dst.read_bytes() != notices_bytes:
                notices_dst.write_bytes(notices_bytes)
            notice_url = f"{url_prefix}packages/{ext_id}/{version}/THIRD_PARTY_NOTICES.txt"

            # Copy icon, README.md, and CHANGELOG.md into packages/<extId>/<version>/ if present
            icon_url = _copy_package_doc(
                zf, names, pkg_out_dir, url_prefix, ext_id, version, manifest.get("icon", ""), "icon.svg"
            )
            readme_url = _copy_package_doc(
                zf, names, pkg_out_dir, url_prefix, ext_id, version, manifest.get("readme", ""), "README.md"
            )
            changelog_url = _copy_package_doc(
                zf, names, pkg_out_dir, url_prefix, ext_id, version, manifest.get("changelog", ""), "CHANGELOG.md"
            )

            # Copy screenshots/* previews into packages/<extId>/<version>/screenshots/ for pre-install viewing
            screenshot_urls: list[str] = []
            for entry_name in sorted(names):
                if not entry_name.startswith("screenshots/") or not is_safe_relative_path(entry_name):
                    continue
                ext_lower = Path(entry_name).suffix.lower()
                if ext_lower not in (".png", ".jpg", ".jpeg", ".webp"):
                    continue
                shot_dst = pkg_out_dir / entry_name
                shot_dst.parent.mkdir(parents=True, exist_ok=True)
                shot_bytes = zf.read(entry_name)
                if not shot_dst.exists() or shot_dst.read_bytes() != shot_bytes:
                    shot_dst.write_bytes(shot_bytes)
                screenshot_urls.append(f"{url_prefix}packages/{ext_id}/{version}/{entry_name}")

        rel_url = f"{url_prefix}packages/{ext_id}/{version}/{srbext.name}"

        verified_pub = bool(manifest.get("verifiedPublisher", manifest.get("verified", False)))
        verified = bool(manifest.get("verified", False)) or verified_pub
        verified_pub = verified_pub or verified

        raw_rating = manifest.get("rating", 0.0)
        raw_rating_count = manifest.get("ratingCount", 0)
        raw_downloads = manifest.get("downloads", 0)
        published_at = str(manifest.get("publishedAt") or now_iso)
        updated_at = str(manifest.get("updatedAt") or now_iso)
        repository = str(manifest.get("repository") or "")

        existing = entries_by_id.get(ext_id)
        if existing is None or _version_sort_key(version) > _version_sort_key(existing["version"]):
            entry = {
                "id": ext_id,
                "publisher": manifest.get("publisher", ext_id.split(".")[0]),
                "name": manifest.get("name", ext_id.split(".", 1)[1]),
                "verified": verified,
                "verifiedPublisher": verified_pub,
                "rating": float(raw_rating) if isinstance(raw_rating, (int, float)) else 0.0,
                "ratingCount": int(raw_rating_count) if isinstance(raw_rating_count, (int, float)) else 0,
                "downloads": int(raw_downloads) if isinstance(raw_downloads, (int, float)) else 0,
                "displayName": manifest.get("displayName", {"en": ext_id}),
                "summary": manifest.get("summary", {"en": ""}),
                "version": version,
                "minSersifVersion": manifest.get("minSersifVersion", "1.0.0"),
                "categories": manifest.get("categories", []),
                "keywords": manifest.get("keywords", []),
                "license": manifest.get("license", "UNKNOWN"),
                "attribution": manifest.get("attribution", ""),
                "noticeUrl": notice_url,
                "readmeUrl": readme_url,
                "changelogUrl": changelog_url,
                "repository": repository,
                "publishedAt": published_at,
                "updatedAt": updated_at,
                "runtimeKind": manifest.get("runtime", {}).get("kind", "zero-code"),
                "platforms": {},
            }
            if icon_url:
                entry["iconUrl"] = icon_url
            if screenshot_urls:
                entry["screenshots"] = screenshot_urls
            if manifest.get("homepage"):
                entry["sourceUrl"] = manifest["homepage"]
            entries_by_id[ext_id] = entry

        if version == entries_by_id[ext_id]["version"]:
            entries_by_id[ext_id]["platforms"][platform] = {
                "downloadUrl": rel_url,
                "sizeBytes": srbext.stat().st_size,
                "unpackedSizeBytes": unpacked_size,
                "sha256": sha256_file(srbext),
                "ed25519Sig": "",
                "keyId": "",
            }

    catalog = {
        "schemaVersion": 1,
        "catalogRevision": revision,
        "generatedAt": now_iso,
        "marketplaceUrl": base_clean,
        "extensions": list(entries_by_id.values()),
    }
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(catalog, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"Wrote catalog with {len(entries_by_id)} extension(s) to {out_path}")


def main() -> None:
    parser = argparse.ArgumentParser(description="Sersif Board Extension Packager & Catalog CLI")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_pack = sub.add_parser("pack", help="Pack an extension directory into a .srbext archive")
    p_pack.add_argument("ext_dir", type=Path)
    p_pack.add_argument("--out", type=Path, default=None)

    p_cat = sub.add_parser("catalog", help="Generate catalog.json from a folder of .srbext files")
    p_cat.add_argument("pkg_dir", type=Path)
    p_cat.add_argument("--base-url", required=True)
    p_cat.add_argument("--out", type=Path, required=True)
    p_cat.add_argument("--revision", type=int, default=1)

    args = parser.parse_args()
    if args.cmd == "pack":
        pack_extension(args.ext_dir, args.out)
    elif args.cmd == "catalog":
        build_catalog(args.pkg_dir, args.base_url, args.out, args.revision)


if __name__ == "__main__":
    main()
