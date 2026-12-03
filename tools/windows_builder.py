"""Build th06ds.nds from a local TH06 installation on Windows."""

from __future__ import annotations

import ctypes
from contextlib import redirect_stdout
import os
from pathlib import Path
from queue import Empty, Queue
import re
import shutil
import subprocess
import sys
from tempfile import NamedTemporaryFile, TemporaryDirectory, gettempdir
from threading import Thread
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
from tkinter.scrolledtext import ScrolledText
import traceback
import webbrowser

from build_assets import build_assets
from build_msgfont import build_msgfont
from build_musicdb import build_musicdb
from build_sound import build_sound
from build_ui import build_ui
from extract_all import ARCHIVES, find_archive, main as extract_archives

FROZEN = getattr(sys, "frozen", False)
APP_DIR = Path(sys.executable).resolve().parent if FROZEN else Path(__file__).resolve().parents[1]
SOURCE_DIR = APP_DIR / "source" if FROZEN else APP_DIR
INSTALLER = "https://github.com/devkitPro/installer/releases/latest"
TOOLCHAIN_FILES = (
    "devkitARM/ds_rules",
    "devkitARM/bin/arm-none-eabi-g++.exe",
    "libnds/include/nds.h",
    "msys2/usr/bin/env.exe",
    "msys2/usr/bin/make.exe",
    "msys2/usr/bin/sed.exe",
    "msys2/usr/bin/sh.exe",
    "tools/bin/ndstool.exe",
)


def make_compatible(path: Path) -> bool:
    # devkitARM's Make rules expand paths as unquoted shell words.
    return re.fullmatch(r"[A-Za-z]:/[A-Za-z0-9_./~-]+", path.as_posix()) is not None


def suggested_toolchain() -> str:
    bundled = APP_DIR / "devkitPro"
    if all((bundled / name).is_file() for name in TOOLCHAIN_FILES):
        return str(bundled)
    default = Path(os.environ.get("SystemDrive", "C:") + "/devkitPro")
    configured = os.environ.get("DEVKITPRO")
    if configured and (Path(configured) / TOOLCHAIN_FILES[0]).is_file():
        return configured
    return str(default)


def build_workspace() -> TemporaryDirectory:
    candidates = [Path(gettempdir())]
    if public := os.environ.get("PUBLIC"):
        candidates.extend((Path(public) / "Documents", Path(public)))
    for parent in candidates:
        if make_compatible(parent):
            try:
                return TemporaryDirectory(prefix="th06ds-", dir=parent)
            except OSError:
                continue
    raise OSError("임시 빌드 폴더를 만들 수 없습니다. TEMP를 쓰기 가능한 영문 경로로 설정해 주세요.")


def run_make(workspace: Path, toolchain: Path, log) -> None:
    if not make_compatible(toolchain):
        # GNU Make cannot use the original path when it contains spaces or
        # characters that the devkitARM rules do not quote.
        log.write("devkitPro를 임시 빌드 폴더에 준비하고 있습니다.\n")
        staged = workspace / "devkitPro"
        for name in ("calico", "devkitARM", "libnds", "msys2", "portlibs", "tools"):
            source = toolchain / name
            if source.is_dir():
                shutil.copytree(source, staged / name)
        toolchain = staged

    arm = toolchain / "devkitARM"
    tools = toolchain / "tools" / "bin"
    msys = toolchain / "msys2" / "usr" / "bin"
    env = os.environ.copy()
    env["DEVKITPRO"] = toolchain.as_posix()
    env["DEVKITARM"] = arm.as_posix()
    env["PATH"] = os.pathsep.join(map(str, (arm / "bin", tools, msys, env.get("PATH", ""))))
    jobs = min(8, os.cpu_count() or 1)
    # Give external devkitPro programs the normal DLL search path instead of
    # PyInstaller's bundled Python dependencies.
    if FROZEN:
        ctypes.windll.kernel32.SetDllDirectoryW(None)
    try:
        process = subprocess.Popen(
            [str(msys / "make.exe"), f"-j{jobs}"],
            cwd=workspace,
            env=env,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            encoding="utf-8",
            errors="replace",
            creationflags=subprocess.CREATE_NO_WINDOW,
        )
    finally:
        if FROZEN:
            ctypes.windll.kernel32.SetDllDirectoryW(ctypes.c_wchar_p(sys._MEIPASS))

    with process:
        for line in process.stdout:
            log.write(line)
        if code := process.wait():
            raise RuntimeError(f"devkitARM 빌드 실패 (종료 코드 {code})")


def publish_rom(rom: Path, output: Path) -> None:
    if not rom.is_file() or rom.stat().st_size == 0:
        raise RuntimeError("빌드 결과에서 th06ds.nds를 찾을 수 없습니다.")
    file = NamedTemporaryFile(dir=output.parent, prefix=".th06ds-", suffix=".tmp", delete=False)
    temporary = Path(file.name)
    try:
        with file, rom.open("rb") as source:
            shutil.copyfileobj(source, file)
        temporary.replace(output)
    finally:
        temporary.unlink(missing_ok=True)


def copy_build_sources(workspace: Path, source: Path) -> None:
    shutil.copy2(source / "Makefile", workspace)
    shutil.copytree(source / "src", workspace / "src")
    (workspace / "resources").mkdir()
    shutil.copy2(source / "resources" / "icon.bmp", workspace / "resources")


class BuildLog:
    def __init__(self, events: Queue, file):
        self.events = events
        self.file = file

    def write(self, line: str) -> None:
        self.file.write(line)
        self.events.put(("log", line))

    def flush(self) -> None:
        self.file.flush()

    def stage(self, number: int, title: str) -> None:
        self.file.flush()
        self.events.put(("stage", (number, title)))
        self.write(f"\n[{number + 1}/5] {title}\n")


def build(game: Path, output: Path, toolchain: Path, events: Queue) -> None:
    log_path = None
    try:
        with NamedTemporaryFile(mode="w", encoding="utf-8", dir=output.parent,
                                prefix="th06ds-build-", suffix=".log", delete=False) as file:
            log_path = Path(file.name)
            log = BuildLog(events, file)
            try:
                with redirect_stdout(log), build_workspace() as location:
                    workspace = Path(location)
                    raw = str(workspace / "raw")
                    data = workspace / "nitrofiles"

                    log.stage(0, "원본 파일 추출 및 검사")
                    extract_archives(str(game), raw)

                    log.stage(1, "그래픽과 스크립트 변환")
                    build_assets(raw, str(data))
                    if not (data / "anm" / "ascii.nan").is_file():
                        raise ValueError("원본 데이터에서 필수 ASCII 애니메이션을 찾을 수 없습니다.")
                    build_ui(str(data))
                    build_musicdb(str(data / "txt" / "musiccmt.txt"), str(data / "txt" / "music.db"))
                    build_msgfont(str(data / "msg"), str(data / "ui"), str(APP_DIR / "NotoSansJP.ttf"))

                    log.stage(2, "음악과 효과음 변환")
                    build_sound(raw, str(data), str(game))

                    log.stage(3, "Nintendo DS ROM 빌드")
                    copy_build_sources(workspace, SOURCE_DIR)
                    run_make(workspace, toolchain, log)

                    log.stage(4, "ROM 저장")
                    publish_rom(workspace / "th06ds.nds", output)
                    log.write(f"빌드 완료 · {output}\n")
            except Exception:
                log.write(traceback.format_exc())
                raise
    except Exception as exc:
        message = str(exc)
        if log_path:
            message += f"\n로그 파일 · {log_path}"
        events.put(("failed", message))
    else:
        events.put(("done", output))


class Wizard:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.events = Queue()
        self.running = False
        self.output = None

        root.title("th06ds Windows 빌드 마법사")
        root.geometry("760x580")
        root.minsize(650, 510)
        root.protocol("WM_DELETE_WINDOW", self.close)

        content = ttk.Frame(root, padding=24)
        content.pack(fill="both", expand=True)
        content.columnconfigure(1, weight=1)
        content.rowconfigure(8, weight=1)

        ttk.Label(content, text="th06ds 빌드 마법사", font=("Segoe UI", 19, "bold")).grid(
            row=0, columnspan=3, sticky="w", pady=(0, 5))
        ttk.Label(content, text="TH06 원본 폴더를 선택한 다음 ROM 빌드를 시작하세요.").grid(
            row=1, columnspan=3, sticky="w", pady=(0, 16))

        self.game = tk.StringVar()
        self.toolchain = tk.StringVar(value=suggested_toolchain())
        self.destination = tk.StringVar(value=str(Path.home()))
        self.inputs = []
        self.folder_row(content, 2, "TH06 원본 폴더", self.game)
        self.folder_row(content, 3, "devkitPro 폴더", self.toolchain)
        self.folder_row(content, 4, "ROM 저장 폴더", self.destination)
        setup = ttk.Frame(content)
        setup.grid(row=5, column=1, columnspan=2, sticky="w", pady=(3, 14))
        if all((APP_DIR / "devkitPro" / name).is_file() for name in TOOLCHAIN_FILES):
            ttk.Label(setup, text="ZIP에 포함된 devkitPro가 기본으로 선택됩니다.").pack(side="left")
        else:
            ttk.Button(setup, text="devkitPro 설치 페이지", command=lambda: webbrowser.open(INSTALLER)).pack(
                side="left", padx=(0, 8))
            ttk.Label(setup, text="Nintendo DS 개발 도구를 선택하세요.").pack(side="left")

        self.status = tk.StringVar(value="빌드 준비")
        ttk.Label(content, textvariable=self.status, wraplength=595).grid(
            row=6, columnspan=3, sticky="w")
        self.progress = ttk.Progressbar(content, maximum=5, mode="determinate")
        self.progress.grid(row=7, columnspan=3, sticky="ew", pady=(6, 10))
        self.console = ScrolledText(content, height=10, wrap="word", state="disabled", font=("Consolas", 9))
        self.console.grid(row=8, columnspan=3, sticky="nsew")

        buttons = ttk.Frame(content)
        buttons.grid(row=9, columnspan=3, sticky="e", pady=(14, 0))
        self.open_button = ttk.Button(buttons, text="결과 폴더 열기", command=self.open_folder, state="disabled")
        self.open_button.pack(side="left", padx=(0, 8))
        self.start_button = ttk.Button(buttons, text="ROM 빌드", command=self.start)
        self.start_button.pack(side="left")
        self.root.after(60, self.read_events)

    def folder_row(self, panel, row: int, title: str, variable: tk.StringVar) -> None:
        ttk.Label(panel, text=title).grid(row=row, column=0, sticky="w", padx=(0, 12), pady=5)
        field = ttk.Entry(panel, textvariable=variable)
        field.grid(row=row, column=1, sticky="ew", pady=5)
        button = ttk.Button(panel, text="찾아보기", command=lambda: self.choose_folder(title, variable))
        button.grid(row=row, column=2, padx=(8, 0), pady=5)
        self.inputs.extend((field, button))

    def choose_folder(self, title: str, variable: tk.StringVar) -> None:
        initial = Path(variable.get() or Path.home())
        result = filedialog.askdirectory(parent=self.root, title=title, mustexist=True,
                                         initialdir=initial if initial.is_dir() else Path.home())
        if result:
            variable.set(result)

    def start(self) -> None:
        try:
            if not self.game.get().strip() or not self.toolchain.get().strip() or not self.destination.get().strip():
                raise ValueError("세 폴더를 모두 선택해 주세요.")
            game = Path(self.game.get()).expanduser().resolve()
            toolchain = Path(self.toolchain.get()).expanduser().resolve()
            destination = Path(self.destination.get()).expanduser().resolve()
            if not game.is_dir() or not destination.is_dir():
                raise ValueError("원본 폴더와 ROM 저장 폴더가 있는지 확인해 주세요.")
            missing = []
            for name in ARCHIVES:
                try:
                    find_archive(str(game), name)
                except FileNotFoundError:
                    missing.append(f"{name}.DAT")
            if missing:
                raise ValueError("TH06 원본 폴더에 필요한 파일이 없습니다.\n" + ", ".join(missing))
            if not all((SOURCE_DIR / name).exists() for name in ("Makefile", "src", "resources/icon.bmp")):
                raise ValueError("빌드 소스를 찾을 수 없습니다. 릴리스 ZIP 전체를 다시 풀어 주세요.")
            if not all((toolchain / name).is_file() for name in TOOLCHAIN_FILES):
                raise ValueError("devkitPro를 찾을 수 없습니다. 릴리스 ZIP 전체를 다시 풀거나 "
                                 "Nintendo DS 개발 도구가 설치된 폴더를 선택해 주세요.")
        except (ValueError, OSError) as exc:
            messagebox.showerror("빌드 설정 확인", str(exc), parent=self.root)
            return

        output = destination / "th06ds.nds"
        if output.exists() and not messagebox.askyesno(
                "ROM 덮어쓰기", f"빌드가 끝나면 다음 파일을 덮어쓸까요?\n{output}", parent=self.root):
            return

        self.console.configure(state="normal")
        self.console.delete("1.0", "end")
        self.console.configure(state="disabled")
        self.progress["value"] = 0
        self.status.set("빌드 시작 중")
        self.output = None
        self.open_button.configure(state="disabled")
        self.set_running(True)
        Thread(target=build, args=(game, output, toolchain, self.events)).start()

    def set_running(self, running: bool) -> None:
        self.running = running
        for widget in (*self.inputs, self.start_button):
            widget.configure(state="disabled" if running else "normal")

    def read_events(self) -> None:
        lines = []
        try:
            for _ in range(400):
                event, value = self.events.get_nowait()
                if event == "log":
                    lines.append(value)
                elif event == "stage":
                    number, title = value
                    self.progress["value"] = number
                    self.status.set(title)
                elif event == "done":
                    self.output = value
                    self.progress["value"] = 5
                    self.status.set(f"빌드 완료 · {value.name}")
                    self.open_button.configure(state="normal")
                    self.set_running(False)
                elif event == "failed":
                    self.status.set("빌드 실패 · 아래 로그에서 원인을 확인하세요.")
                    self.set_running(False)
                    lines.append(f"\n{value}\n")
        except Empty:
            pass
        if lines:
            self.console.configure(state="normal")
            self.console.insert("end", "".join(lines))
            self.console.see("end")
            self.console.configure(state="disabled")
        self.root.after(60, self.read_events)

    def open_folder(self) -> None:
        if self.output:
            try:
                os.startfile(self.output.parent)
            except OSError as exc:
                messagebox.showerror("저장 폴더를 열 수 없습니다", str(exc), parent=self.root)

    def close(self) -> None:
        if self.running:
            messagebox.showinfo("빌드 중", "빌드가 끝난 뒤 창을 닫아 주세요.", parent=self.root)
        else:
            self.root.destroy()


def main() -> None:
    if os.name != "nt":
        raise SystemExit("Run this wizard on Windows.")
    root = tk.Tk()
    Wizard(root)
    root.mainloop()


if __name__ == "__main__":
    main()
