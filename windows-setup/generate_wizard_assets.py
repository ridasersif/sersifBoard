#!/usr/bin/env python3
"""Deterministic wizard BMP3 & ICO asset generator for Sersif Board Windows installer."""

from __future__ import annotations

import base64
import io
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from PIL import Image


SIDEBAR_WIDTH = 328
SIDEBAR_HEIGHT = 628
HEADER_WIDTH = 300
HEADER_HEIGHT = 114
ICO_SIZES = (16, 32, 48, 256)

# Square face-centered framing crop on Gemini_Generated_Image_jde883jde883jde8.jpeg (1752x2336)
PORTRAIT_CROP_BOX = (96, 120, 1656, 1680)
# Inner crop on tracked ui/pixmaps/rida-sersif-avatar.png (224x224) stripping its baked-in ring
AVATAR_PNG_CROP_BOX = (8, 8, 216, 216)
SIDEBAR_PORTRAIT_DIAMETER = 144
HEADER_PORTRAIT_DIAMETER = 88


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


def build_circular_portrait_image(
    portrait_source: Path,
    diameter: int,
    ring_width: float = 2.5,
    from_avatar_png: bool = False,
) -> "Image.Image":
    from PIL import Image, ImageDraw

    ss = 4
    hi_d = diameter * ss

    src = Image.open(portrait_source).convert("RGBA")
    if from_avatar_png:
        src = src.crop(AVATAR_PNG_CROP_BOX)
        flat = Image.new("RGBA", src.size, (230, 232, 235, 255))
        src = Image.alpha_composite(flat, src)
    else:
        src = src.crop(PORTRAIT_CROP_BOX)
    cropped = src.resize((hi_d, hi_d), Image.Resampling.LANCZOS)

    # Anti-aliased circular alpha mask (inset slightly so outer anti-aliasing never clips)
    mask = Image.new("L", (hi_d, hi_d), 0)
    mdraw = ImageDraw.Draw(mask)
    pad = max(1, ss // 2)
    mdraw.ellipse([(pad, pad), (hi_d - 1 - pad, hi_d - 1 - pad)], fill=255)

    canvas = Image.new("RGBA", (hi_d, hi_d), (0, 0, 0, 0))
    canvas.paste(cropped, (0, 0), mask)

    # Crisp inner dark rim + studio #38BDF8 border ring
    rdraw = ImageDraw.Draw(canvas)
    ring_px = max(ss, int(round(ring_width * ss)))
    inner_rim = max(2, ss)
    rim_inset = pad + ring_px
    rdraw.ellipse(
        [(rim_inset, rim_inset), (hi_d - 1 - rim_inset, hi_d - 1 - rim_inset)],
        outline=(13, 20, 32, 110),
        width=inner_rim,
    )
    rdraw.ellipse(
        [(pad, pad), (hi_d - 1 - pad, hi_d - 1 - pad)],
        outline=(56, 189, 248, 255),
        width=ring_px,
    )

    return canvas.resize((diameter, diameter), Image.Resampling.LANCZOS)


def resolve_portrait_source(repo_root: Path) -> tuple[Path, bool]:
    raw_jpeg = repo_root / "Gemini_Generated_Image_jde883jde883jde8.jpeg"
    if raw_jpeg.is_file():
        return raw_jpeg, False
    avatar_png = repo_root / "ui" / "pixmaps" / "rida-sersif-avatar.png"
    if avatar_png.is_file():
        return avatar_png, True
    raise FileNotFoundError(
        f"Missing portrait source: expected {raw_jpeg} or {avatar_png}"
    )


def portrait_data_uri(
    portrait_source: Path,
    diameter: int,
    ring_width: float,
    from_avatar_png: bool,
) -> str:
    # Render at 2x target size for ultra-crisp SVG rasterization
    portrait_img = build_circular_portrait_image(
        portrait_source,
        diameter=diameter * 2,
        ring_width=ring_width * 2,
        from_avatar_png=from_avatar_png,
    )
    buf = io.BytesIO()
    portrait_img.save(buf, format="PNG")
    b64 = base64.b64encode(buf.getvalue()).decode("ascii")
    return f"data:image/png;base64,{b64}"


def build_sidebar_svg(logo_data_uri: str, portrait_uri: str) -> str:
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
    <radialGradient id="logoGlow" cx="50%" cy="16%" r="36%">
      <stop offset="0%" stop-color="#38BDF8" stop-opacity="0.26"/>
      <stop offset="50%" stop-color="#0066CC" stop-opacity="0.12"/>
      <stop offset="100%" stop-color="#111824" stop-opacity="0"/>
    </radialGradient>
    <radialGradient id="portraitGlow" cx="50%" cy="51%" r="38%">
      <stop offset="0%" stop-color="#38BDF8" stop-opacity="0.34"/>
      <stop offset="55%" stop-color="#0066CC" stop-opacity="0.14"/>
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
    <linearGradient id="creatorCardGrad" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#172436"/>
      <stop offset="100%" stop-color="#0E1725"/>
    </linearGradient>
  </defs>

  <!-- Base Eclipse Dark Pro gradient -->
  <rect width="{SIDEBAR_WIDTH}" height="{SIDEBAR_HEIGHT}" fill="url(#bgGrad)"/>
  <rect width="{SIDEBAR_WIDTH}" height="{SIDEBAR_HEIGHT}" fill="url(#logoGlow)"/>
  <rect width="{SIDEBAR_WIDTH}" height="{SIDEBAR_HEIGHT}" fill="url(#portraitGlow)"/>

  <!-- Subtle whiteboard coordinate grid -->
  <g>
    {grid_markup}
  </g>

  <!-- Geometric studio accents (ink curves & compass arcs) -->
  <circle cx="290" cy="70" r="115" fill="none" stroke="#38BDF8" stroke-opacity="0.10" stroke-width="1.5"/>
  <circle cx="38" cy="540" r="140" fill="none" stroke="#0066CC" stroke-opacity="0.16" stroke-width="2"/>
  <path d="M -20 498 Q 140 452 348 516" fill="none" stroke="#38BDF8" stroke-opacity="0.12" stroke-width="1.5"/>

  <!-- Top and right accent borders -->
  <rect x="0" y="0" width="{SIDEBAR_WIDTH}" height="5" fill="url(#accentBar)"/>
  <rect x="{SIDEBAR_WIDTH - 3}" y="0" width="3" height="{SIDEBAR_HEIGHT}" fill="#0066CC" fill-opacity="0.55"/>

  <!-- Top brand badge & title -->
  <rect x="124" y="26" width="80" height="80" rx="20" fill="url(#cardGrad)"
        stroke="#38BDF8" stroke-opacity="0.45" stroke-width="1.8"/>
  <rect x="127" y="29" width="74" height="74" rx="17" fill="none"
        stroke="#FFFFFF" stroke-opacity="0.06" stroke-width="1"/>
  <image x="131" y="33" width="66" height="66" xlink:href="{logo_data_uri}"/>

  <text x="164" y="138" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="25" font-weight="700"
        letter-spacing="1.4" fill="#F8FAFC">SERSIF BOARD</text>
  <text x="164" y="162" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="12.5" font-weight="600"
        letter-spacing="0.3" fill="#94A3B8">Interactive Teaching Studio</text>

  <!-- Version pill -->
  <rect x="114" y="178" width="100" height="28" rx="14"
        fill="#0D2B4B" stroke="#38BDF8" stroke-width="1.5"/>
  <text x="164" y="197" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="13.5" font-weight="700"
        letter-spacing="1" fill="#E0F2FE">V1.0.0</text>

  <!-- Focal Creator Portrait Studio Card -->
  <rect x="24" y="226" width="280" height="274" rx="24" fill="url(#creatorCardGrad)"
        stroke="#38BDF8" stroke-opacity="0.45" stroke-width="1.8"/>
  <rect x="27" y="229" width="274" height="268" rx="21" fill="none"
        stroke="#FFFFFF" stroke-opacity="0.06" stroke-width="1"/>

  <!-- Subtle outer studio ring framing the prominent portrait -->
  <circle cx="164" cy="318" r="80" fill="none" stroke="#38BDF8" stroke-opacity="0.22" stroke-width="1.2"/>
  <image x="92" y="246" width="{SIDEBAR_PORTRAIT_DIAMETER}" height="{SIDEBAR_PORTRAIT_DIAMETER}" xlink:href="{portrait_uri}"/>

  <text x="164" y="424" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="21" font-weight="700"
        letter-spacing="0.4" fill="#F8FAFC">Rida Sersif</text>
  <text x="164" y="450" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="12.5" font-weight="600"
        letter-spacing="0.3" fill="#7DD3FC">Sersif Académie  •  2026</text>
  <text x="164" y="476" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="11" font-weight="600"
        letter-spacing="0.3" fill="#94A3B8">Closed Source  •  Windows Studio</text>

  <!-- Divider & feature strip -->
  <rect x="44" y="522" width="240" height="1.5" fill="url(#dividerGrad)"/>
  <text x="164" y="554" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="12" font-weight="600"
        fill="#7DD3FC">.SRB  •  PDF Dock  •  6 Themes</text>
  <text x="164" y="582" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="10.5" font-weight="600"
        fill="#64748B">Precision Stylus Whiteboard</text>
</svg>
"""


def build_header_svg(logo_data_uri: str, portrait_uri: str) -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"
     width="{HEADER_WIDTH}" height="{HEADER_HEIGHT}" viewBox="0 0 {HEADER_WIDTH} {HEADER_HEIGHT}">
  <defs>
    <linearGradient id="hdrCard" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#111824"/>
      <stop offset="100%" stop-color="#182231"/>
    </linearGradient>
    <radialGradient id="hdrPortraitGlow" cx="82%" cy="50%" r="24%">
      <stop offset="0%" stop-color="#38BDF8" stop-opacity="0.28"/>
      <stop offset="100%" stop-color="#111824" stop-opacity="0"/>
    </radialGradient>
    <linearGradient id="hdrAccent" x1="0%" y1="0%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#0066CC"/>
      <stop offset="100%" stop-color="#38BDF8"/>
    </linearGradient>
  </defs>

  <!-- Clean white header background matching MUI_BGCOLOR FFFFFF -->
  <rect width="{HEADER_WIDTH}" height="{HEADER_HEIGHT}" fill="#FFFFFF"/>

  <!-- Sleek Eclipse Dark Pro studio emblem card -->
  <rect x="4" y="6" width="292" height="102" rx="16" fill="url(#hdrCard)"
        stroke="#0066CC" stroke-opacity="0.75" stroke-width="2"/>
  <rect x="4" y="6" width="292" height="102" rx="16" fill="url(#hdrPortraitGlow)"/>
  <rect x="16" y="97" width="176" height="3.5" rx="1.75" fill="url(#hdrAccent)"/>

  <!-- Left: Sersif Board logo -->
  <image x="14" y="31" width="44" height="44" xlink:href="{logo_data_uri}"/>

  <!-- Center: Crisp studio wordmark, version pill & creator attribution -->
  <text x="65" y="34"
        font-family="Segoe UI, Arial, sans-serif" font-size="17" font-weight="700"
        letter-spacing="0.4" fill="#F8FAFC">Sersif Board</text>
  <rect x="65" y="45" width="46" height="18" rx="9" fill="#0D2B4B" stroke="#38BDF8" stroke-width="1.2"/>
  <text x="88" y="57.5" text-anchor="middle"
        font-family="Segoe UI, Arial, sans-serif" font-size="10" font-weight="700"
        fill="#E0F2FE">V1.0.0</text>
  <text x="117" y="58"
        font-family="Segoe UI, Arial, sans-serif" font-size="11.5" font-weight="600"
        fill="#E2E8F0">Rida Sersif</text>
  <text x="65" y="81"
        font-family="Segoe UI, Arial, sans-serif" font-size="11" font-weight="600"
        fill="#7DD3FC">Sersif Académie</text>

  <!-- Right: Prominent circular studio portrait -->
  <image x="202" y="13" width="{HEADER_PORTRAIT_DIAMETER}" height="{HEADER_PORTRAIT_DIAMETER}" xlink:href="{portrait_uri}"/>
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


def generate_with_pillow_fallback(
    logo_png: Path,
    portrait_source: Path,
    from_avatar_png: bool,
    assets_dir: Path,
) -> None:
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
    sidebar_portrait = build_circular_portrait_image(
        portrait_source,
        diameter=SIDEBAR_PORTRAIT_DIAMETER,
        ring_width=3.5,
        from_avatar_png=from_avatar_png,
    )
    header_portrait = build_circular_portrait_image(
        portrait_source,
        diameter=HEADER_PORTRAIT_DIAMETER,
        ring_width=3.0,
        from_avatar_png=from_avatar_png,
    )

    # Sidebar 328x628 BMP3
    sidebar = Image.new("RGB", (SIDEBAR_WIDTH, SIDEBAR_HEIGHT), (17, 24, 36))
    draw = ImageDraw.Draw(sidebar)
    for y in range(SIDEBAR_HEIGHT):
        t = y / max(1, SIDEBAR_HEIGHT - 1)
        r = int(13 + (24 - 13) * t)
        g = int(20 + (34 - 20) * t)
        b = int(32 + (49 - 32) * t)
        draw.line([(0, y), (SIDEBAR_WIDTH, y)], fill=(r, g, b))
    for x in range(28, SIDEBAR_WIDTH, 28):
        draw.line([(x, 0), (x, SIDEBAR_HEIGHT)], fill=(22, 34, 52), width=1)
    for y in range(28, SIDEBAR_HEIGHT, 28):
        draw.line([(0, y), (SIDEBAR_WIDTH, y)], fill=(22, 34, 52), width=1)

    draw.rectangle([(0, 0), (SIDEBAR_WIDTH, 4)], fill=(56, 189, 248))
    draw.rectangle([(SIDEBAR_WIDTH - 3, 0), (SIDEBAR_WIDTH, SIDEBAR_HEIGHT)], fill=(0, 82, 165))
    draw.rounded_rectangle([(124, 26), (204, 106)], radius=20, fill=(24, 34, 49), outline=(56, 189, 248), width=2)
    logo_sidebar = logo.resize((66, 66), Image.Resampling.LANCZOS)
    sidebar.paste(logo_sidebar, (131, 33), logo_sidebar)
    draw.text((164, 130), "SERSIF BOARD", fill=(248, 250, 252), font=load_font(24, bold=True), anchor="mm")
    draw.text((164, 155), "Interactive Teaching Studio", fill=(148, 163, 184), font=load_font(12), anchor="mm")
    draw.rounded_rectangle([(114, 178), (214, 206)], radius=14, fill=(13, 43, 75), outline=(56, 189, 248), width=2)
    draw.text((164, 192), "V1.0.0", fill=(224, 242, 254), font=load_font(13, bold=True), anchor="mm")

    draw.rounded_rectangle([(24, 226), (304, 500)], radius=24, fill=(20, 31, 47), outline=(44, 128, 178), width=2)
    draw.ellipse([(84, 238), (244, 398)], outline=(30, 82, 122), width=1)
    sidebar.paste(sidebar_portrait, (92, 246), sidebar_portrait)
    draw.text((164, 418), "Rida Sersif", fill=(248, 250, 252), font=load_font(21, bold=True), anchor="mm")
    draw.text((164, 444), "Sersif Académie  •  2026", fill=(125, 211, 252), font=load_font(12, bold=True), anchor="mm")
    draw.text((164, 470), "Closed Source  •  Windows Studio", fill=(148, 163, 184), font=load_font(11, bold=True), anchor="mm")

    draw.line([(44, 522), (284, 522)], fill=(38, 102, 152), width=2)
    draw.text((164, 548), ".SRB  •  PDF Dock  •  6 Themes", fill=(125, 211, 252), font=load_font(12, bold=True), anchor="mm")
    draw.text((164, 576), "Precision Stylus Whiteboard", fill=(100, 116, 139), font=load_font(10, bold=True), anchor="mm")
    sidebar.save(assets_dir / "wizard-sidebar.bmp", format="BMP")

    # Header 300x114 BMP3
    header = Image.new("RGB", (HEADER_WIDTH, HEADER_HEIGHT), (255, 255, 255))
    hdraw = ImageDraw.Draw(header)
    hdraw.rounded_rectangle([(4, 6), (296, 108)], radius=16, fill=(17, 24, 36), outline=(0, 102, 204), width=2)
    hdraw.rounded_rectangle([(16, 97), (192, 100)], radius=2, fill=(56, 189, 248))
    logo_header = logo.resize((44, 44), Image.Resampling.LANCZOS)
    header.paste(logo_header, (14, 31), logo_header)
    hdraw.text((65, 28), "Sersif Board", fill=(248, 250, 252), font=load_font(17, bold=True), anchor="lm")
    hdraw.rounded_rectangle([(65, 45), (111, 63)], radius=9, fill=(13, 43, 75), outline=(56, 189, 248), width=1)
    hdraw.text((88, 54), "V1.0.0", fill=(224, 242, 254), font=load_font(10, bold=True), anchor="mm")
    hdraw.text((117, 54), "Rida Sersif", fill=(226, 232, 240), font=load_font(11, bold=True), anchor="lm")
    hdraw.text((65, 76), "Sersif Académie", fill=(125, 211, 252), font=load_font(11, bold=True), anchor="lm")
    header.paste(header_portrait, (202, 13), header_portrait)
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

    portrait_source, from_avatar_png = resolve_portrait_source(repo_root)

    sidebar_bmp = assets_dir / "wizard-sidebar.bmp"
    header_bmp = assets_dir / "wizard-header.bmp"
    ico_file = assets_dir / "sersifboard.ico"

    rsvg_bin = find_tool("rsvg-convert")
    magick_bin = find_tool("magick")

    if rsvg_bin and magick_bin:
        render_path = "primary SVG (rsvg-convert + magick)"
        logo_b64 = base64.b64encode(logo_png.read_bytes()).decode("ascii")
        logo_uri = f"data:image/png;base64,{logo_b64}"
        sidebar_portrait_uri = portrait_data_uri(
            portrait_source,
            diameter=SIDEBAR_PORTRAIT_DIAMETER,
            ring_width=3.5,
            from_avatar_png=from_avatar_png,
        )
        header_portrait_uri = portrait_data_uri(
            portrait_source,
            diameter=HEADER_PORTRAIT_DIAMETER,
            ring_width=3.0,
            from_avatar_png=from_avatar_png,
        )

        with tempfile.TemporaryDirectory() as tmpdir:
            tmp = Path(tmpdir)
            sidebar_svg = tmp / "wizard-sidebar.svg"
            header_svg = tmp / "wizard-header.svg"
            sidebar_svg.write_text(
                build_sidebar_svg(logo_uri, sidebar_portrait_uri), encoding="utf-8"
            )
            header_svg.write_text(
                build_header_svg(logo_uri, header_portrait_uri), encoding="utf-8"
            )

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
        render_path = "Pillow fallback"
        generate_with_pillow_fallback(logo_png, portrait_source, from_avatar_png, assets_dir)

    verify_bmp3(sidebar_bmp, SIDEBAR_WIDTH, SIDEBAR_HEIGHT)
    verify_bmp3(header_bmp, HEADER_WIDTH, HEADER_HEIGHT)
    if not ico_file.is_file() or ico_file.stat().st_size == 0:
        raise ValueError(f"Generated ICO is empty or missing: {ico_file}")

    print(
        f"Generated verified BMP3/ICO assets in {assets_dir} using {render_path} "
        f"(portrait={portrait_source.name})"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
