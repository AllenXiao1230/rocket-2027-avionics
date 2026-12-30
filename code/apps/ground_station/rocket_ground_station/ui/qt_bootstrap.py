"""macOS Qt5 plugin bootstrap for iCloud-synced virtual environments.

When a `.venv` lives inside an iCloud Drive FileProvider directory (such as
`~/Documents` on macOS), FileProvider periodically re-applies the BSD
`UF_HIDDEN` flag recursively onto dot-prefixed directories and everything
inside them. Qt5's `QFactoryLoader` skips hidden entries when calling
`QDir::entryList()`, so `QApplication` aborts with:

    qt.qpa.plugin: Could not find the Qt platform plugin "cocoa" in ""

Calling `ensure_qt_plugin_path()` BEFORE importing/constructing `QApplication`
mirrors `PyQt5/Qt5/plugins` into a deterministic cache under
`tempfile.gettempdir()`, clears `UF_HIDDEN` on the copy, symlinks `lib/` back
to the original `PyQt5/Qt5/lib` so `@loader_path/../../lib/...` rpaths resolve
identically, and exports `QT_PLUGIN_PATH` / `QT_QPA_PLATFORM_PLUGIN_PATH`.
"""

from __future__ import annotations

import ctypes
import ctypes.util
import hashlib
import importlib.util
import os
import shutil
import stat
import sys
import tempfile
from pathlib import Path

_UF_HIDDEN = getattr(stat, "UF_HIDDEN", 0x8000)


def _is_hidden(path: Path) -> bool:
    try:
        st = os.stat(path)
    except OSError:
        return False
    return bool(getattr(st, "st_flags", 0) & _UF_HIDDEN)


def _clear_hidden_recursive(root: Path) -> None:
    if not hasattr(os, "chflags"):
        return
    for dirpath, dirnames, filenames in os.walk(root):
        current = Path(dirpath)
        for p in [current, *(current / n for n in dirnames), *(current / n for n in filenames)]:
            try:
                st = os.stat(p, follow_symlinks=False)
                flags = getattr(st, "st_flags", 0)
                if flags & _UF_HIDDEN:
                    os.chflags(p, flags & ~_UF_HIDDEN)
            except OSError:
                continue


def _locate_pyqt5_qt5_dir() -> Path | None:
    try:
        spec = importlib.util.find_spec("PyQt5")
    except (ImportError, ModuleNotFoundError, ValueError):
        return None
    if spec is None or spec.origin is None:
        return None
    return Path(spec.origin).resolve().parent / "Qt5"


def disable_macos_open_file_args() -> bool:
    """Prevent macOS AppKit from treating Python script paths as Open File events.

    On macOS, running ``python main.py`` passes ``argv[1] = "main.py"`` to
    AppKit. Inside ``QApplication.exec()``, ``-[NSApplication finishLaunching]``
    dispatches non-flag file arguments to ``_doOpenFile:ok:tryTemp:``, which
    aborts with ``std::bad_alloc`` inside PyQt5's ``libqcocoa.dylib``.
    Registering ``NSTreatUnknownArgumentsAsOpen = NO`` in-memory via
    ``registerDefaults:`` disables that path without modifying user plists.
    """

    if sys.platform != "darwin":
        return False

    try:
        objc_path = ctypes.util.find_library("objc") or "/usr/lib/libobjc.dylib"
        foundation_path = (
            ctypes.util.find_library("Foundation")
            or "/System/Library/Frameworks/Foundation.framework/Foundation"
        )
        objc = ctypes.cdll.LoadLibrary(objc_path)
        ctypes.cdll.LoadLibrary(foundation_path)

        objc.objc_getClass.restype = ctypes.c_void_p
        objc.objc_getClass.argtypes = [ctypes.c_char_p]
        objc.sel_registerName.restype = ctypes.c_void_p
        objc.sel_registerName.argtypes = [ctypes.c_char_p]

        msg_void = ctypes.CFUNCTYPE(
            ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p
        )(("objc_msgSend", objc))
        msg_str = ctypes.CFUNCTYPE(
            ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_char_p
        )(("objc_msgSend", objc))
        msg_bool = ctypes.CFUNCTYPE(
            ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_bool
        )(("objc_msgSend", objc))
        msg_dict = ctypes.CFUNCTYPE(
            ctypes.c_void_p,
            ctypes.c_void_p,
            ctypes.c_void_p,
            ctypes.c_void_p,
            ctypes.c_void_p,
        )(("objc_msgSend", objc))
        msg_reg = ctypes.CFUNCTYPE(
            None, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p
        )(("objc_msgSend", objc))

        defaults_cls = objc.objc_getClass(b"NSUserDefaults")
        string_cls = objc.objc_getClass(b"NSString")
        number_cls = objc.objc_getClass(b"NSNumber")
        dict_cls = objc.objc_getClass(b"NSDictionary")
        if not (defaults_cls and string_cls and number_cls and dict_cls):
            return False

        defaults = msg_void(
            defaults_cls, objc.sel_registerName(b"standardUserDefaults")
        )
        key = msg_str(
            string_cls,
            objc.sel_registerName(b"stringWithUTF8String:"),
            b"NSTreatUnknownArgumentsAsOpen",
        )
        val_no = msg_bool(
            number_cls, objc.sel_registerName(b"numberWithBool:"), False
        )
        reg_dict = msg_dict(
            dict_cls,
            objc.sel_registerName(b"dictionaryWithObject:forKey:"),
            val_no,
            key,
        )
        if not (defaults and key and val_no and reg_dict):
            return False
        msg_reg(defaults, objc.sel_registerName(b"registerDefaults:"), reg_dict)
        return True
    except (OSError, AttributeError, ValueError):
        return False


def ensure_qt_plugin_path(
    *,
    force: bool = False,
    qt5_root: Path | None = None,
    cache_base: Path | None = None,
) -> Path | None:
    """Ensure Qt5 plugins are visible to `QFactoryLoader` on macOS.

    Must only use the standard library and MUST NOT import `PyQt5`.
    Returns the staged plugins path when staging is used/configured, else None.
    """

    if sys.platform == "darwin":
        disable_macos_open_file_args()

    if sys.platform != "darwin" and not force:
        return None

    existing = os.environ.get("QT_PLUGIN_PATH")
    if existing and not force:
        existing_cocoa = Path(existing) / "platforms" / "libqcocoa.dylib"
        if existing_cocoa.is_file() and not _is_hidden(existing_cocoa):
            return Path(existing)

    qt5_dir = qt5_root if qt5_root is not None else _locate_pyqt5_qt5_dir()
    if qt5_dir is None:
        return None

    plugins_src = qt5_dir / "plugins"
    lib_src = qt5_dir / "lib"
    cocoa_src = plugins_src / "platforms" / "libqcocoa.dylib"
    if not cocoa_src.is_file():
        return None

    if not force and not (
        _is_hidden(plugins_src) or _is_hidden(cocoa_src.parent) or _is_hidden(cocoa_src)
    ):
        return None

    base = cache_base if cache_base is not None else Path(tempfile.gettempdir())
    digest = hashlib.sha256(str(plugins_src.resolve()).encode("utf-8")).hexdigest()[:12]
    cache_root = base / f"rocket_gs_qt5_{digest}"
    cache_plugins = cache_root / "plugins"
    cache_lib = cache_root / "lib"
    stamp_file = cache_root / ".stamp"

    cocoa_stat = os.stat(cocoa_src)
    expected_stamp = f"{cocoa_stat.st_size}:{cocoa_stat.st_mtime_ns}"
    cache_cocoa = cache_plugins / "platforms" / "libqcocoa.dylib"

    needs_copy = not cache_cocoa.is_file()
    if not needs_copy:
        try:
            needs_copy = stamp_file.read_text(encoding="utf-8").strip() != expected_stamp
        except OSError:
            needs_copy = True

    if needs_copy:
        tmp_plugins = cache_root / f"plugins.tmp.{os.getpid()}"
        cache_root.mkdir(parents=True, exist_ok=True)
        if tmp_plugins.exists():
            shutil.rmtree(tmp_plugins, ignore_errors=True)
        shutil.copytree(plugins_src, tmp_plugins, symlinks=True)
        _clear_hidden_recursive(tmp_plugins)
        if cache_plugins.exists():
            shutil.rmtree(cache_plugins, ignore_errors=True)
        tmp_plugins.rename(cache_plugins)
        stamp_file.write_text(expected_stamp, encoding="utf-8")

    if lib_src.is_dir():
        desired_target = str(lib_src.resolve())
        link_ok = False
        if cache_lib.is_symlink():
            try:
                link_ok = os.readlink(cache_lib) == desired_target
            except OSError:
                link_ok = False
        if not link_ok:
            if cache_lib.is_symlink() or cache_lib.is_file():
                cache_lib.unlink()
            elif cache_lib.is_dir():
                shutil.rmtree(cache_lib, ignore_errors=True)
            cache_lib.symlink_to(desired_target)

    _clear_hidden_recursive(cache_root)

    os.environ["QT_PLUGIN_PATH"] = str(cache_plugins)
    os.environ["QT_QPA_PLATFORM_PLUGIN_PATH"] = str(cache_plugins / "platforms")
    return cache_plugins
