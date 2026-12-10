#!/bin/bash
set -u

# Windows packaging script. This does the following:
# 1. Run "install" target from CMake into setup folder
# 2. Copy runtime dependencies into setup folder
# 3. Regenerate loaders.cache, compile schemas, update icon cache, and strip binaries
# 4. Create version file and execute NSIS to create installer

if [ -z "${1:-}" ]; then
    build_dir="$(pwd)"
else
    build_dir="$(cd "$1" && pwd)" || exit 1
fi
setup_dir_name="dist"  # Same as in sersifboard.nsi
installer_name="SersifBoard-setup.exe"  # Same as in sersifboard.nsi
setup_dir="$build_dir/$setup_dir_name"
script_dir="$(dirname "$(readlink -f "$0")")"
echo "Installing to $setup_dir and making installer $build_dir/$installer_name"

prefix="${MSYSTEM_PREFIX:-/ucrt64}"
echo "Set prefix to ${prefix}"

# delete old setup, if there
echo "clean dist folder"
rm -rf "$setup_dir"
rm -f "$build_dir/$installer_name"

mkdir -p "$setup_dir/bin" "$setup_dir/lib" "$setup_dir/etc" "$setup_dir/share"

echo "copy installed files"
(cd "$build_dir" && cmake --install . --prefix "$setup_dir") || exit 1

if [[ ! -f "$setup_dir/bin/SersifBoard.exe" && -f "$setup_dir/bin/SersifBoard.exe.new" ]]; then
    echo "using SersifBoard.exe.new fallback"
    mv -f "$setup_dir/bin/SersifBoard.exe.new" "$setup_dir/bin/SersifBoard.exe"
fi

echo "copy helper executables and qpdf runtime"
for helper_exe in gspawn-win64-helper.exe gspawn-win64-helper-console.exe gdbus.exe; do
    if [[ -f "$prefix/bin/$helper_exe" ]]; then
        cp -f "$prefix/bin/$helper_exe" "$setup_dir/bin/" || exit 1
    else
        echo "Warning: optional helper $prefix/bin/$helper_exe not found"
    fi
done

shopt -s nullglob
qpdf_dlls=("$prefix"/bin/libqpdf*.dll)
if [[ ${#qpdf_dlls[@]} -gt 0 ]]; then
    cp -f "${qpdf_dlls[@]}" "$setup_dir/bin/" || exit 1
fi
shopt -u nullglob

echo "copy pixbuf libs"
if [[ -d "$prefix/lib/gdk-pixbuf-2.0" ]]; then
    cp -r "$prefix/lib/gdk-pixbuf-2.0" "$setup_dir/lib/" || exit 1
    find "$setup_dir/lib/gdk-pixbuf-2.0" -type f \( -name '*.dll.a' -o -name '*.a' -o -name '*.la' \) -delete
fi

echo "copy lua-gobject and dependencies (if available)"
if [[ -f "$prefix/bin/libgirepository-2.0-0.dll" ]]; then
    cp -f "$prefix/bin/libgirepository-2.0-0.dll" "$setup_dir/bin/" || exit 1
fi
if [[ -d "$prefix/lib/girepository-1.0" ]]; then
    shopt -s nullglob
    typelibs=("$prefix"/lib/girepository-1.0/*.typelib)
    if [[ ${#typelibs[@]} -gt 0 ]]; then
        mkdir -p "$setup_dir/lib/girepository-1.0"
        cp -f "${typelibs[@]}" "$setup_dir/lib/girepository-1.0/" || exit 1
    fi
    shopt -u nullglob
fi
if [[ -f "$prefix/lib/lua/5.5/LuaGObject/lua_gobject_core.dll" ]]; then
    mkdir -p "$setup_dir/lib/lua/5.5/LuaGObject"
    cp -f "$prefix/lib/lua/5.5/LuaGObject/lua_gobject_core.dll" "$setup_dir/lib/lua/5.5/LuaGObject/" || exit 1
fi
if [[ -f "$prefix/share/lua/5.5/LuaGObject.lua" ]]; then
    mkdir -p "$setup_dir/share/lua/5.5"
    cp -f "$prefix/share/lua/5.5/LuaGObject.lua" "$setup_dir/share/lua/5.5/" || exit 1
fi
if [[ -d "$prefix/share/lua/5.5/LuaGObject" ]]; then
    mkdir -p "$setup_dir/share/lua/5.5"
    cp -r "$prefix/share/lua/5.5/LuaGObject" "$setup_dir/share/lua/5.5/" || exit 1
fi

echo "copy transitive runtime DLL closure"
declare -A visited_bins
declare -A copied_dlls
queue=()

for seed in \
    "$setup_dir/bin/SersifBoard.exe" \
    "$setup_dir/bin/SersifBoard-wrapper.exe" \
    "$setup_dir/bin"/gspawn-win64-helper*.exe \
    "$setup_dir/bin/gdbus.exe" \
    "$setup_dir/bin"/libqpdf*.dll \
    "$setup_dir/bin/libgirepository-2.0-0.dll"; do
    if [[ -f "$seed" ]]; then
        queue+=("$seed")
    fi
done

while IFS= read -r -d '' extra_dll; do
    queue+=("$extra_dll")
done < <(find "$setup_dir/lib" -type f -name '*.dll' -print0 2>/dev/null)

for ((i = 0; i < ${#queue[@]}; ++i)); do
    target="${queue[$i]}"
    [[ -n "${visited_bins[$target]+seen}" ]] && continue
    visited_bins["$target"]=1

    while IFS= read -r dll_path; do
        [[ -z "$dll_path" ]] && continue
        dll_name="$(basename "$dll_path")"
        dll_key="${dll_name,,}"
        if [[ -z "${copied_dlls[$dll_key]+copied}" && -f "$prefix/bin/$dll_name" ]]; then
            copied_dlls["$dll_key"]=1
            cp -f "$prefix/bin/$dll_name" "$setup_dir/bin/" || exit 1
            queue+=("$setup_dir/bin/$dll_name")
        fi
    done < <(ldd "$target" 2>/dev/null | grep -Eio "${prefix}/bin/[^[:space:]]+\.dll" | sort -u)

    if command -v objdump >/dev/null 2>&1; then
        while IFS= read -r dll_name; do
            [[ -z "$dll_name" ]] && continue
            dll_key="${dll_name,,}"
            if [[ -z "${copied_dlls[$dll_key]+copied}" && -f "$prefix/bin/$dll_name" ]]; then
                copied_dlls["$dll_key"]=1
                cp -f "$prefix/bin/$dll_name" "$setup_dir/bin/" || exit 1
                queue+=("$setup_dir/bin/$dll_name")
            fi
        done < <(objdump -p "$target" 2>/dev/null | awk '/DLL Name:/ { print $3 }' | sort -u)
    fi
done

# Ensure libssl/libcrypto are present if referenced
for crypto_dll in "$prefix"/bin/lib{ssl,crypto}*.dll; do
    if [[ -f "$crypto_dll" ]]; then
        crypto_name="$(basename "$crypto_dll")"
        if [[ ! -f "$setup_dir/bin/$crypto_name" ]] && ldd "$setup_dir/bin/SersifBoard.exe" 2>/dev/null | grep -qi "$crypto_name"; then
            cp -f "$crypto_dll" "$setup_dir/bin/" || exit 1
        fi
    fi
done

# Exclude gtk3-demo and any import/static archives
rm -f "$setup_dir/bin/gtk3-demo.exe"
find "$setup_dir/lib" -type f \( -name '*.dll.a' -o -name '*.a' -o -name '*.la' \) -delete

echo "Installing GTK/Glib translations"
for trans in "$build_dir"/po/*.gmo; do
    [ -f "$trans" ] || break

    locale="$(basename -s .gmo "$trans")"
    locale_no_country="${locale%%_*}"

    for f in "glib20.mo" "gdk-pixbuf.mo" "gtk30.mo" "gtk30-properties.mo"; do
        if [[ -f "$prefix/share/locale/$locale/LC_MESSAGES/$f" ]]; then
            install -Dm644 "$prefix/share/locale/$locale/LC_MESSAGES/$f" "$setup_dir/share/locale/$locale/LC_MESSAGES/$f"
        elif [[ "$locale" != "$locale_no_country" && -f "$prefix/share/locale/$locale_no_country/LC_MESSAGES/$f" ]]; then
            install -Dm644 "$prefix/share/locale/$locale_no_country/LC_MESSAGES/$f" "$setup_dir/share/locale/$locale_no_country/LC_MESSAGES/$f"
        fi
    done
done

echo "copy fontconfig configuration"
if [[ -d "$prefix/etc/fonts" ]]; then
    cp -r "$prefix/etc/fonts" "$setup_dir/etc/" || exit 1
fi

echo "copy themes"
if [[ -d "$prefix/share/themes" ]]; then
    cp -r "$prefix/share/themes" "$setup_dir/share/" || exit 1
fi

echo "copy icons"
if [[ -d "$prefix/share/icons" ]]; then
    cp -r "$prefix/share/icons" "$setup_dir/share/" || exit 1
fi

echo "copy glib shared"
if [[ -d "$prefix/share/glib-2.0" ]]; then
    cp -r "$prefix/share/glib-2.0" "$setup_dir/share/" || exit 1
fi

echo "copy poppler shared"
if [[ -d "$prefix/share/poppler" ]]; then
    cp -r "$prefix/share/poppler" "$setup_dir/share/" || exit 1
fi

echo "copy gtksourceview shared"
if [[ -d "$prefix/share/gtksourceview-4" ]]; then
    cp -r "$prefix/share/gtksourceview-4" "$setup_dir/share/" || exit 1
fi

loaders_dir="$setup_dir/lib/gdk-pixbuf-2.0/2.10.0/loaders"
loaders_cache="$setup_dir/lib/gdk-pixbuf-2.0/2.10.0/loaders.cache"
if command -v gdk-pixbuf-query-loaders >/dev/null 2>&1 && [[ -d "$loaders_dir" ]]; then
    echo "regenerate gdk-pixbuf loaders.cache"
    gdk-pixbuf-query-loaders "$loaders_dir"/*.dll |
        tr -d '\r' |
        sed -E 's|^"(.*[/\\])?lib[/\\]+gdk-pixbuf-2\.0[/\\]+2\.10\.0[/\\]+loaders[/\\]+([^"\\\/]+\.dll)"|"lib\\\\gdk-pixbuf-2.0\\\\2.10.0\\\\loaders\\\\\2"|' \
        > "$loaders_cache" || exit 1
fi

if command -v glib-compile-schemas >/dev/null 2>&1 && [[ -d "$setup_dir/share/glib-2.0/schemas" ]]; then
    echo "compile glib schemas"
    glib-compile-schemas "$setup_dir/share/glib-2.0/schemas" || exit 1
fi

if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    if [[ -f "$setup_dir/share/icons/hicolor/index.theme" ]]; then
        echo "update hicolor icon cache"
        gtk-update-icon-cache -f -t "$setup_dir/share/icons/hicolor" || exit 1
    fi
    if [[ -f "$setup_dir/share/sersif-board/ui/icons/hicolor/index.theme" ]]; then
        echo "update sersif-board emoji icon cache"
        gtk-update-icon-cache -f -t "$setup_dir/share/sersif-board/ui/icons/hicolor" || exit 1
    fi
fi

if command -v strip >/dev/null 2>&1; then
    echo "strip bundled binaries"
    find "$setup_dir/bin" "$setup_dir/lib" -type f \( -name '*.exe' -o -name '*.dll' \) -print0 |
        while IFS= read -r -d '' binfile; do
            strip --strip-unneeded "$binfile" 2>/dev/null || true
        done
fi

echo "create installer"
version="$(sed '1!d' "$build_dir/VERSION" | tr -d '\r')"
vi_base="$(printf '%s' "$version" | sed -E 's/^([0-9]+\.[0-9]+\.[0-9]+).*/\1/')"
if [[ ! "$vi_base" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    vi_base="1.0.0"
fi
vi_version="${vi_base}.0"

echo "verify wizard visual assets"
if command -v python3 >/dev/null 2>&1; then
    python3 "$script_dir/generate_wizard_assets.py" || {
        echo "Warning: wizard asset regeneration failed; using tracked assets under $script_dir/assets" >&2
    }
elif command -v python >/dev/null 2>&1; then
    python "$script_dir/generate_wizard_assets.py" || {
        echo "Warning: wizard asset regeneration failed; using tracked assets under $script_dir/assets" >&2
    }
fi
for req_asset in wizard-sidebar.bmp wizard-header.bmp sersifboard.ico; do
    if [[ ! -f "$script_dir/assets/$req_asset" ]]; then
        echo "Error: missing wizard asset $script_dir/assets/$req_asset" >&2
        exit 1
    fi
done

app_icon="$build_dir/src/win32/sersifboard.ico"
if [[ ! -f "$app_icon" ]]; then
    app_icon="$script_dir/assets/sersifboard.ico"
fi

makensis_bin=""
if command -v makensis >/dev/null 2>&1; then
    makensis_bin="$(command -v makensis)"
elif [[ -x "/ucrt64/bin/makensis.exe" ]]; then
    makensis_bin="/ucrt64/bin/makensis.exe"
elif [[ -x "/c/Program Files (x86)/NSIS/Bin/makensis.exe" ]]; then
    makensis_bin="/c/Program Files (x86)/NSIS/Bin/makensis.exe"
else
    echo "Error: makensis not found in PATH, /ucrt64/bin/makensis.exe, or /c/Program Files (x86)/NSIS/Bin/makensis.exe" >&2
    exit 1
fi

nsi_setup_dir="$setup_dir"
nsi_output_file="$build_dir/$installer_name"
nsi_script_dir="$script_dir"
nsi_app_icon="$app_icon"
if command -v cygpath >/dev/null 2>&1; then
    nsi_setup_dir="$(cygpath -w "$setup_dir")"
    nsi_output_file="$(cygpath -w "$build_dir/$installer_name")"
    nsi_script_dir="$(cygpath -w "$script_dir")"
    nsi_app_icon="$(cygpath -w "$app_icon")"
fi

"$makensis_bin" -INPUTCHARSET UTF8 -NOCD                \
    -DSERSIFBOARD_VERSION="$version"                    \
    -DSERSIFBOARD_VI_VERSION="$vi_version"              \
    -DAPP_ICON_FILE="$nsi_app_icon"                     \
    -DSETUP_DIR="$nsi_setup_dir"                        \
    -DOUTPUT_INSTALLER_FILE="$nsi_output_file"          \
    -DSCRIPT_DIR="$nsi_script_dir"                      \
    "$script_dir/sersifboard.nsi" || exit 1

echo "finished"
