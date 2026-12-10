#!/usr/bin/env python3
"""Deterministic wizard BMP3 & ICO asset generator for Sersif Board Windows installer."""

from __future__ import annotations

import base64
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


SIDEBAR_WIDTH = 328
SIDEBAR_HEIGHT = 628
HEADER_WIDTH = 300
HEADER_HEIGHT = 114
ICO_SIZES = (16, 32, 48, 256)


def find_tool(name: str) -> str | None:
    exe = shutil.which(name)
    if exe:
        return exe
    for candidate_dir in (
        Path(r"C:\msys64\ucrt64\bin"),
        Path(r"C:\msys64\mingw64\bin"),
        Path("/ucrt64/bin"),
        Path("/mingw64/bin"),
    ):
        for suffix in (".exe", ""):
            candidate = candidate_dir / f"{name}{suffix}"
            if candidate.is_file():
                return str(candidate)
    return None


def build_sidebar_svg(logo_data_uri: str) -> str:
    grid_lines: list[str] = []
    for x in range(28, SIDEBAR_WIDTH, 28):
        grid_lines.append(
            f'<line x1="{x}" y1="0" x2="{x}" y2="{SIDEBAR_HEIGHT}" '
            f'stroke="#38BDF8" stroke-opacity="0.045" stroke-width="1"/>'
        )
    for y in range(28, SIDEBAR_HEIGHT, 28):
        grid_lines.append(
            f'<line x1="0" y1="{y}" x2="{SIDEBAR_WIDTH}" y2="{y}" '
            f'stroke="#38BDF8" stroke-opacity="0.045" stroke-width="1"/>'
        )
    grid_markup = "\n    ".join(grid_lines)

    return f"""<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"
     width="{SIDEBAR_WIDTH}" height="{SIDEBAR_HEIGHT}" viewBox="0 0 {SIDEBAR_WIDTH} {SIDEBAR_HEIGHT}">
  <defs>
    <linearGradient id="bgGrad" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#0D1420"/>
      <stop offset="52%" stop-color="#111824"/>
      <stop offset="100%" stop-color="#182231"/>
    </linearGradient>
    <radialGradient id="logoGlow" cx="50%" cy="29%" r="48%">
      <stop offset="0%" stop-color="#38BDF8" stop-opacity="0.34"/>
      <stop offset="45%" stop-color="#0066CC" stop-opacity="0.16"/>
      <stop offset="100%" stop-color="#111824" stop-opacity="0"/>
    </radialGradient>
    <linearGradient id="accentBar" x1="0%" y1="0%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#0066CC"/>
      <stop offset="55%" stop-color="#38BDF8"/>
      <stop offset="100%" stop-color="#0066CC"/>
    </linearGradient>
    <linearGradient id="dividerGrad" x1="0%" y1="0%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#38BDF8" stop-opacity="0"/>
      <stop offset="50%" stop-color="#38BDF8" stop-opacity="0.55"/>
      <stop offset="100%" stop-color="#38BDF8" stop-opacity="0"/>
    </linearGradient>
    <linearGradient id="cardGrad" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#1A2638"/>
      <stop offset="100%" stop-color="#111A28"/>
    </linearGradient>
  </defs>

  <!-- Base Eclipse Dark Pro gradient -->
  <rect width="{SIDEBAR_WIDTH}" height="{SIDEBAR_HEIGHT}" fill="url(#bgGrad)"/>
  <rect width="{SIDEBAR_WIDTH}" height="{SIDEBAR_HEIGHT}" fill="url(#logoGlow)"/>

  <!-- Subtle whiteboard coordinate grid -->
  <g>
    {grid_markup}
  </g>

  <!-- Geometric studio accents (ink curves & compass arcs) -->
  <circle cx="290" cy="70" r="115" fill="none" stroke="#38BDF8" stroke-opacity="0.10" stroke-width="1.5"/>
  <circle cx="38" cy="540" r="140" fill="none" stroke="#0066CC" stroke-opacity="0.16" stroke-width="2"/>
  <path d="M -20 430 Q 140 375 348 455" fill="none" stroke="#38BDF8" stroke-opacity="0.14" stroke-width="2"/>
  <path d="M -10 448 Q 160 398 348 475" fill="none" stroke="#0066CC" stroke-opacity="0.22" stroke-width="1.5"/>

  <!-- Top and right accent borders -->
  <rect x="0" y="0" width="{SIDEBAR_WIDTH}" height="5" fill="url(#accentBar)"/>
  <rect x="{SIDEBAR_WIDTH - 3}" y="0" width="3" height="{SIDEBAR_HEIGHT}" fill="#0066CC" fill-opacity="0.55"/>

  <!-- Logo frame -->
  <rect x="64" y="72" width="200" height="200" rx="34" fill="url(#cardGrad)"
        stroke="#38BDF8" stroke-opacity="0.42" stroke-width="2"/>
  <rect x="68" y="76" width="192" height="192" rx="30" fill="none"
        stroke="#FFFFFF" stroke-opacity="0.06" stroke-width="1"/>
  <image x="78" y="86" width="172" height="172" xlink:href="{logo_data_uri}"/>

  <!-- Product title & subtitle -->
  <text x="164" y="324" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="28" font-weight="700"
        letter-spacing="1.4" fill="#F8FAFC">SERSIF BOARD</text>
  <text x="164" y="354" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="13.5" font-weight="600"
        letter-spacing="0.4" fill="#94A3B8">Interactive Teaching Studio</text>

  <!-- Version pill -->
  <rect x="112" y="378" width="104" height="32" rx="16"
        fill="#0D2B4B" stroke="#38BDF8" stroke-width="1.5"/>
  <text x="164" y="399" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="15" font-weight="700"
        letter-spacing="1" fill="#E0F2FE">V1.0.0</text>

  <!-- Feature tags -->
  <text x="164" y="452" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="12" font-weight="600"
        fill="#7DD3FC">.SRB  •  PDF Dock  •  6 Themes</text>

  <!-- Bottom attribution -->
  <rect x="44" y="514" width="240" height="1.5" fill="url(#dividerGrad)"/>
  <text x="164" y="552" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="16" font-weight="700"
        letter-spacing="0.5" fill="#F1F5F9">Rida Sersif</text>
  <text x="164" y="578" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="12" font-weight="600"
        letter-spacing="0.4" fill="#94A3B8">2026  •  GNU GPLv2+</text>
</svg>
"""


def build_header_svg(logo_data_uri: str) -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"
     width="{HEADER_WIDTH}" height="{HEADER_HEIGHT}" viewBox="0 0 {HEADER_WIDTH} {HEADER_HEIGHT}">
  <defs>
    <linearGradient id="hdrCard" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#111824"/>
      <stop offset="100%" stop-color="#182231"/>
    </linearGradient>
    <linearGradient id="hdrAccent" x1="0%" y1="0%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#0066CC"/>
      <stop offset="100%" stop-color="#38BDF8"/>
    </linearGradient>
  </defs>

  <!-- Clean white header background matching MUI_BGCOLOR FFFFFF -->
  <rect width="{HEADER_WIDTH}" height="{HEADER_HEIGHT}" fill="#FFFFFF"/>

  <!-- Sleek Eclipse Dark Pro studio emblem card -->
  <rect x="8" y="10" width="284" height="94" rx="16" fill="url(#hdrCard)"
        stroke="#0066CC" stroke-opacity="0.7" stroke-width="2"/>
  <rect x="18" y="96" width="264" height="4" rx="2" fill="url(#hdrAccent)"/>

  <!-- Logo -->
  <image x="24" y="21" width="68" height="68" xlink:href="{logo_data_uri}"/>

  <!-- Crisp studio wordmark & version -->
  <text x="106" y="49"
        font-family="Segoe UI, Arial, sans-serif" font-size="22" font-weight="700"
        letter-spacing="0.8" fill="#F8FAFC">Sersif Board</text>
  <rect x="106" y="60" width="68" height="22" rx="11" fill="#0D2B4B" stroke="#38BDF8" stroke-width="1.2"/>
  <text x="140" y="75.5" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="12" font-weight="700"
        fill="#E0F2FE">V1.0.0</text>
  <text x="184" y="75.5"
        font-family="Segoe UI, Arial, sans-serif" font-size="12" font-weight="600"
        fill="#94A3B8">Rida Sersif</text>
</svg>
"""


def render_with_rsvg_and_magick(
    rsvg_bin: str,
    magick_bin: str,
    svg_path: Path,
    out_bmp_path: Path,
    width: int,
    height: int,
) -> None:
    with tempfile.TemporaryDirectory() as tmpdir:
        tmp_png = Path(tmpdir) / f"{out_bmp_path.stem}.png"
        subprocess.run(
            [
                rsvg_bin,
                "--width",
                str(width),
                "--height",
                str(height),
                str(svg_path),
                "-o",
                str(tmp_png),
            ],
            check=True,
        )
        subprocess.run(
            [
                magick_bin,
                str(tmp_png),
                "-background",
                "#FFFFFF",
                "-alpha",
                "remove",
                "-alpha",
                "off",
                "-type",
                "TrueColor",
                "-compress",
                "None",
                f"BMP3:{out_bmp_path}",
            ],
            check=True,
        )


def generate_ico_with_rsvg_and_magick(
    rsvg_bin: str,
    magick_bin: str,
    source_svg: Path,
    out_ico: Path,
) -> None:
    with tempfile.TemporaryDirectory() as tmpdir:
        pngs: list[str] = []
        for size in ICO_SIZES:
            png_path = Path(tmpdir) / f"icon-{size}.png"
            subprocess.run(
                [
                    rsvg_bin,
                    "--width",
                    str(size),
                    "--height",
                    str(size),
                    str(source_svg),
                    "-o",
                    str(png_path),
                ],
                check=True,
            )
            pngs.append(str(png_path))
        subprocess.run([magick_bin, *pngs, str(out_ico)], check=True)


def generate_with_pillow_fallback(logo_png: Path, assets_dir: Path) -> None:
    from PIL import Image, ImageDraw, ImageFont

    def load_font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
        candidates = (
            [r"C:\Windows\Fonts\segoeuib.ttf", r"C:\Windows\Fonts\arialbd.ttf"]
            if bold
            else [r"C:\Windows\Fonts\segoeui.ttf", r"C:\Windows\Fonts\arial.ttf"]
        )
        for path in candidates:
            if os.path.isfile(path):
                return ImageFont.truetype(path, size)
        return ImageFont.load_default()

    logo = Image.open(logo_png).convert("RGBA")

    # Sidebar 328x628 BMP3
    sidebar = Image.new("RGB", (SIDEBAR_WIDTH, SIDEBAR_HEIGHT), (17, 24, 36))
    draw = ImageDraw.Draw(sidebar)
    for y in range(SIDEBAR_HEIGHT):
        t = y / max(1, SIDEBAR_HEIGHT - 1)
        r = int(13 + (24 - 13) * t)
        g = int(20 + (34 - 20) * t)
        b = int(32 + (49 - 32) * t)
        draw.line([(0, y), (SIDEBAR_WIDTH, y)], fill=(r, g, b))
    draw.rectangle([(0, 0), (SIDEBAR_WIDTH, 4)], fill=(56, 189, 248))
    draw.rounded_rectangle([(64, 72), (264, 272)], radius=34, fill=(24, 34, 49), outline=(56, 189, 248), width=2)
    logo_sidebar = logo.resize((172, 172), Image.Resampling.LANCZOS)
    sidebar.paste(logo_sidebar, (78, 86), logo_sidebar)
    draw.text((164, 316), "SERSIF BOARD", fill=(248, 250, 252), font=load_font(26, bold=True), anchor="mm")
    draw.text((164, 348), "Interactive Teaching Studio", fill=(148, 163, 184), font=load_font(13), anchor="mm")
    draw.rounded_rectangle([(112, 378), (216, 410)], radius=16, fill=(13, 43, 75), outline=(56, 189, 248), width=2)
    draw.text((164, 394), "V1.0.0", fill=(224, 242, 254), font=load_font(15, bold=True), anchor="mm")
    draw.text((164, 548), "Rida Sersif", fill=(241, 245, 249), font=load_font(16, bold=True), anchor="mm")
    draw.text((164, 574), "2026 • GNU GPLv2+", fill=(148, 163, 184), font=load_font(12), anchor="mm")
    sidebar.save(assets_dir / "wizard-sidebar.bmp", format="BMP")

    # Header 300x114 BMP3
    header = Image.new("RGB", (HEADER_WIDTH, HEADER_HEIGHT), (255, 255, 255))
    hdraw = ImageDraw.Draw(header)
    hdraw.rounded_rectangle([(8, 10), (292, 104)], radius=16, fill=(17, 24, 36), outline=(0, 102, 204), width=2)
    hdraw.rounded_rectangle([(18, 96), (282, 100)], radius=2, fill=(56, 189, 248))
    logo_header = logo.resize((68, 68), Image.Resampling.LANCZOS)
    header.paste(logo_header, (24, 21), logo_header)
    hdraw.text((106, 42), "Sersif Board", fill=(248, 250, 252), font=load_font(22, bold=True), anchor="lm")
    hdraw.rounded_rectangle([(106, 60), (174, 82)], radius=11, fill=(13, 43, 75), outline=(56, 189, 248), width=1)
    hdraw.text((140, 71), "V1.0.0", fill=(224, 242, 254), font=load_font(12, bold=True), anchor="mm")
    hdraw.text((184, 71), "Rida Sersif", fill=(148, 163, 184), font=load_font(12, bold=True), anchor="lm")
    header.save(assets_dir / "wizard-header.bmp", format="BMP")

    # Multi-res ICO
    logo.save(
        assets_dir / "sersifboard.ico",
        format="ICO",
        sizes=[(s, s) for s in ICO_SIZES],
    )


def verify_bmp3(path: Path, expected_w: int, expected_h: int) -> None:
    data = path.read_bytes()
    if data[:2] != b"BM":
        raise ValueError(f"{path} is not a BMP file")
    dib_size = struct.unpack_from("<I", data, 14)[0]
    width, height, planes, bpp, compression = struct.unpack_from("<iiHHI", data, 18)
    if dib_size != 40:
        raise ValueError(f"{path} must be BMP3 (DIB header 40 bytes, got {dib_size})")
    if (width, abs(height)) != (expected_w, expected_h):
        raise ValueError(f"{path} dimensions {width}x{abs(height)} != {expected_w}x{expected_h}")
    if planes != 1 or bpp != 24 or compression != 0:
        raise ValueError(f"{path} must be 24-bit uncompressed RGB BMP3 (got bpp={bpp}, compression={compression})")


def main() -> int:
    script_dir = Path(__file__).resolve().parent
    repo_root = script_dir.parent
    assets_dir = script_dir / "assets"
    assets_dir.mkdir(parents=True, exist_ok=True)

    logo_png = repo_root / "ui" / "pixmaps" / "ma.sersifacademie.sersifboard.png"
    logo_svg = repo_root / "ui" / "pixmaps" / "ma.sersifacademie.sersifboard.svg"
    if not logo_png.is_file():
        raise FileNotFoundError(f"Missing source logo PNG: {logo_png}")

    sidebar_bmp = assets_dir / "wizard-sidebar.bmp"
    header_bmp = assets_dir / "wizard-header.bmp"
    ico_file = assets_dir / "sersifboard.ico"

    rsvg_bin = find_tool("rsvg-convert")
    magick_bin = find_tool("magick")

    if rsvg_bin and magick_bin:
        logo_b64 = base64.b64encode(logo_png.read_bytes()).decode("ascii")
        logo_uri = f"data:image/png;base64,{logo_b64}"

        with tempfile.TemporaryDirectory() as tmpdir:
            tmp = Path(tmpdir)
            sidebar_svg = tmp / "wizard-sidebar.svg"
            header_svg = tmp / "wizard-header.svg"
            sidebar_svg.write_text(build_sidebar_svg(logo_uri), encoding="utf-8")
            header_svg.write_text(build_header_svg(logo_uri), encoding="utf-8")

            render_with_rsvg_and_magick(
                rsvg_bin, magick_bin, sidebar_svg, sidebar_bmp, SIDEBAR_WIDTH, SIDEBAR_HEIGHT
            )
            render_with_rsvg_and_magick(
                rsvg_bin, magick_bin, header_svg, header_bmp, HEADER_WIDTH, HEADER_HEIGHT
            )

        icon_source = logo_svg if logo_svg.is_file() else logo_png
        if icon_source.suffix.lower() == ".svg":
            generate_ico_with_rsvg_and_magick(rsvg_bin, magick_bin, icon_source, ico_file)
        else:
            subprocess.run(
                [magick_bin, str(icon_source), "-define", "icon:auto-resize=16,32,48,256", str(ico_file)],
                check=True,
            )
    else:
        generate_with_pillow_fallback(logo_png, assets_dir)

    verify_bmp3(sidebar_bmp, SIDEBAR_WIDTH, SIDEBAR_HEIGHT)
    verify_bmp3(header_bmp, HEADER_WIDTH, HEADER_HEIGHT)
    if not ico_file.is_file() or ico_file.stat().st_size == 0:
        raise ValueError(f"Generated ICO is empty or missing: {ico_file}")

    print(f"Generated verified BMP3/ICO assets in {assets_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
