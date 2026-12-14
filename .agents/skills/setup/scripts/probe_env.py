"""Probe host build, WebAssembly, and optional agent/RE toolchains for Lemmings Webolution."""

from __future__ import annotations

import argparse
import json
import os
import platform
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]


def norm(path: Path | str | None) -> str | None:
    if not path:
        return None
    return str(Path(path).resolve()).replace("\\", "/")


def first_existing(candidates: list[Path]) -> Path | None:
    for candidate in candidates:
        if candidate.exists():
            return candidate
    return None


def cmd_version(exe: str | Path | None, args: list[str] | None = None) -> str | None:
    if not exe:
        return None
    try:
        out = subprocess.check_output(
            [str(exe), *(args or ["--version"])],
            stderr=subprocess.STDOUT,
            text=True,
            timeout=5,
        )
    except Exception:
        return None
    first = next((line.strip() for line in out.splitlines() if line.strip()), "")
    m = re.search(r"\b\d+\.\d+(?:\.\d+)*\b", first)
    return m.group(0) if m else first[:60]


def which_any(*names: str) -> str | None:
    for name in names:
        found = shutil.which(name)
        if found:
            return norm(found)
    return None


def detect_msys2() -> Path | None:
    candidates = []
    if env := os.environ.get("MSYS2_ROOT"):
        candidates.append(Path(env))
    candidates.extend([
        Path("C:/progs/msys2"),
        Path("C:/msys64"),
        Path("C:/msys2"),
        Path("C:/tools/msys64"),
    ])
    for root in candidates:
        if (root / "usr/bin/bash.exe").is_file():
            return root
    return None


def detect_emsdk() -> Path | None:
    candidates = []
    if env := os.environ.get("EMSDK"):
        candidates.append(Path(env))
    candidates.extend([
        ROOT / "build/emsdk",
        Path("C:/progs/emsdk"),
        Path.home() / "emsdk",
    ])
    for root in candidates:
        if (root / "upstream/emscripten").is_dir():
            return root
    return None


def detect_ghidra() -> Path | None:
    candidates = []
    if env := os.environ.get("GHIDRA_INSTALL_DIR"):
        candidates.append(Path(env))
    for base in (Path("C:/progs/ghidra"), Path("C:/tools"), Path.home() / "ghidra", Path("/opt")):
        if base.is_dir():
            candidates.extend(sorted(base.glob("ghidra_*"), reverse=True))
    headless = "support/analyzeHeadless.bat" if os.name == "nt" else "support/analyzeHeadless"
    for root in candidates:
        if (root / headless).is_file():
            return root
    return None


def detect_java() -> tuple[str | None, str | None]:
    candidates = []
    if env := os.environ.get("JAVA_HOME"):
        candidates.append(Path(env))
    if os.name == "nt":
        for base in (Path("C:/Program Files/Java"), Path("C:/Program Files/Eclipse Adoptium")):
            if base.is_dir():
                candidates.extend(sorted(base.glob("jdk*"), reverse=True))
    exe_name = "bin/java.exe" if os.name == "nt" else "bin/java"
    for home in candidates:
        exe = home / exe_name
        if exe.is_file():
            return norm(home), norm(exe)
    found = which_any("java")
    if found:
        return norm(Path(found).parents[1]), found
    return None, None


def probe() -> dict:
    system = platform.system().lower()
    is_win = system == "windows"

    game_dir = ROOT / "Lemmings Revolution"
    game_data = {
        "directory": norm(game_dir),
        "lemmings_box": (game_dir / "lemmings.box").is_file(),
        "patch_box": (game_dir / "patch.box").is_file(),
        "reference_exe": (game_dir / "Lemmings Revolution.exe").is_file(),
    }

    native: dict[str, object] = {}
    if is_win:
        msys2 = detect_msys2()
        ucrt_bin = (msys2 / "ucrt64/bin") if msys2 else None
        mingw32_bin = (msys2 / "mingw32/bin") if msys2 else None
        gxx = (ucrt_bin / "g++.exe") if ucrt_bin and (ucrt_bin / "g++.exe").is_file() else None
        cmake = (ucrt_bin / "cmake.exe") if ucrt_bin and (ucrt_bin / "cmake.exe").is_file() else None
        ctest = (ucrt_bin / "ctest.exe") if ucrt_bin and (ucrt_bin / "ctest.exe").is_file() else None
        ninja = (ucrt_bin / "ninja.exe") if ucrt_bin and (ucrt_bin / "ninja.exe").is_file() else None
        sdl2 = (ucrt_bin / "SDL2.dll") if ucrt_bin and (ucrt_bin / "SDL2.dll").is_file() else None
        gxx_x86 = (mingw32_bin / "g++.exe") if mingw32_bin and (mingw32_bin / "g++.exe").is_file() else None
        native = {
            "msys2_root": norm(msys2),
            "runtime_bin": norm(ucrt_bin) if ucrt_bin and ucrt_bin.is_dir() else None,
            "gcc": {"path": norm(gxx), "version": cmd_version(gxx)},
            "gcc_x86": {"path": norm(gxx_x86), "version": cmd_version(gxx_x86)},
            "cmake": {"path": norm(cmake), "version": cmd_version(cmake)},
            "ctest": {"path": norm(ctest), "version": cmd_version(ctest)},
            "ninja": {"path": norm(ninja), "version": cmd_version(ninja)},
            "sdl2": {"path": norm(sdl2), "present": sdl2 is not None},
        }
    else:
        gxx = which_any("g++", "clang++")
        cmake = which_any("cmake")
        ctest = which_any("ctest")
        ninja = which_any("ninja")
        pkg_config = which_any("pkg-config", "pkgconf")
        sdl2_ver = cmd_version(pkg_config, ["--modversion", "sdl2"]) if pkg_config else None
        native = {
            "gcc": {"path": gxx, "version": cmd_version(gxx)},
            "cmake": {"path": cmake, "version": cmd_version(cmake)},
            "ctest": {"path": ctest, "version": cmd_version(ctest)},
            "ninja": {"path": ninja, "version": cmd_version(ninja)},
            "pkg_config": {"path": pkg_config},
            "sdl2": {"version": sdl2_ver, "present": sdl2_ver is not None},
        }

    emsdk = detect_emsdk()
    emcc = None
    emsdk_node = None
    if emsdk:
        emcc_cand = emsdk / ("upstream/emscripten/emcc.bat" if is_win else "upstream/emscripten/emcc")
        if emcc_cand.is_file():
            emcc = emcc_cand
        node_bins = sorted((emsdk / "node").glob("*/bin/node*" if not is_win else "*/bin/node.exe"), reverse=True)
        if node_bins:
            emsdk_node = node_bins[0]
    if not emcc:
        found_emcc = which_any("emcc.bat", "emcc")
        emcc = Path(found_emcc) if found_emcc else None

    web = {
        "emsdk": norm(emsdk),
        "emcc": norm(emcc),
        "emsdk_node": norm(emsdk_node),
        "node": which_any("node"),
    }

    git_exe = None
    if is_win and Path("C:/Program Files/Git/cmd/git.exe").is_file():
        git_exe = norm("C:/Program Files/Git/cmd/git.exe")
    else:
        git_exe = which_any("git")

    java_home, java_exe = detect_java()
    ghidra_dir = detect_ghidra()
    ghidra_headless = (
        norm(ghidra_dir / ("support/analyzeHeadless.bat" if is_win else "support/analyzeHeadless"))
        if ghidra_dir
        else None
    )

    rea_candidates = []
    codex_candidates = []
    if is_win:
        if appdata := os.environ.get("APPDATA"):
            rea_candidates.append(Path(appdata) / "npm/node_modules/rea-agents/scripts/rea.mjs")
        if localappdata := os.environ.get("LOCALAPPDATA"):
            codex_candidates.append(Path(localappdata) / "Programs/OpenAI/Codex/bin/codex.exe")
    rea_mjs = first_existing(rea_candidates)
    codex_exe = which_any("codex") or norm(first_existing(codex_candidates))

    optional = {
        "python": norm(sys.executable),
        "git": git_exe,
        "java_home": java_home,
        "java": java_exe,
        "ghidra_dir": norm(ghidra_dir),
        "ghidra_headless": ghidra_headless,
        "rea": norm(rea_mjs),
        "codex": codex_exe,
        "claude": which_any("claude"),
        "agy": which_any("agy"),
    }

    return {
        "os": system,
        "arch": platform.machine(),
        "repository": norm(ROOT),
        "game_data": game_data,
        "native": native,
        "web": web,
        "optional": optional,
    }


def print_text(info: dict) -> None:
    print(f"OS: {info['os']} ({info['arch']})")
    print(f"Repo: {info['repository']}")
    gd = info["game_data"]
    print(
        f"Game data: lemmings.box={'OK' if gd['lemmings_box'] else 'MISSING'}, "
        f"patch.box={'OK' if gd['patch_box'] else 'MISSING'}, "
        f"reference_exe={'OK' if gd['reference_exe'] else 'missing (optional for clone builds)'}"
    )
    print("\nNative build toolchain:")
    for key, val in info["native"].items():
        print(f"  {key}: {val}")
    print("\nWebAssembly (Emscripten):")
    for key, val in info["web"].items():
        print(f"  {key}: {val}")
    print("\nGeneral / optional agent & RE tools:")
    for key, val in info["optional"].items():
        print(f"  {key}: {val}")


def update_windows_registry(info: dict, apply: bool) -> int:
    if info["os"] != "windows":
        print("--update-registry currently applies only to Windows agent configs.")
        return 1

    tools_path = ROOT / "agent/tools.windows.json"
    data = json.loads(tools_path.read_text(encoding="utf-8"))
    data["repository"] = info["repository"]
    if info["native"].get("runtime_bin"):
        data["runtime_bin"] = info["native"]["runtime_bin"]

    def set_path(tool_key: str, new_path: str | None) -> None:
        if new_path and tool_key in data["tools"]:
            data["tools"][tool_key]["path"] = new_path

    set_path("gcc", info["native"]["gcc"]["path"])
    set_path("gcc_x86", info["native"]["gcc_x86"]["path"])
    set_path("cmake", info["native"]["cmake"]["path"])
    set_path("ctest", info["native"]["ctest"]["path"])
    set_path("ninja", info["native"]["ninja"]["path"])
    set_path("sdl2", info["native"]["sdl2"]["path"])
    set_path("python", info["optional"]["python"])
    set_path("git", info["optional"]["git"])
    set_path("java", info["optional"]["java"])
    set_path("ghidra", info["optional"]["ghidra_headless"])
    set_path("rea", info["optional"]["rea"])
    set_path("codex", info["optional"]["codex"])
    set_path("claude", info["optional"]["claude"])
    set_path("agy", info["optional"]["agy"])
    if info["web"].get("emcc"):
        set_path("emsdk", info["web"]["emcc"])
    if info["web"].get("emsdk_node") and "emsdk" in data["tools"]:
        data["tools"]["emsdk"]["node"] = info["web"]["emsdk_node"]

    rea_runtime_path = ROOT / "agent/rea-static.runtime.json"
    rea_runtime = json.loads(rea_runtime_path.read_text(encoding="utf-8"))
    if info["web"].get("node") and info["optional"].get("rea"):
        rea_runtime["command"] = [info["web"]["node"], info["optional"]["rea"], "mcp"]
    if info["optional"].get("java_home"):
        rea_runtime.setdefault("env", {})["JAVA_HOME"] = info["optional"]["java_home"]
    if info["optional"].get("ghidra_dir"):
        rea_runtime.setdefault("env", {})["GHIDRA_INSTALL_DIR"] = info["optional"]["ghidra_dir"]

    rea_mcp_path = ROOT / "agent/rea-static.mcp.json"
    rea_mcp = json.loads(rea_mcp_path.read_text(encoding="utf-8"))
    if info["optional"].get("python"):
        rea_mcp["mcpServers"]["rea_static"]["command"] = info["optional"]["python"]

    if not apply:
        print("Dry-run only (pass --apply to write under supervise.RepositoryLease).")
        print("Would update: agent/tools.windows.json, agent/rea-static.runtime.json, agent/rea-static.mcp.json")
        return 0

    sys.path.insert(0, str(ROOT / "tools/agent_control"))
    import supervise

    backup_dir = ROOT / "build/lead/setup-backup"
    backup_dir.mkdir(parents=True, exist_ok=True)
    with supervise.RepositoryLease(ROOT):
        for p, obj in (
            (tools_path, data),
            (rea_runtime_path, rea_runtime),
            (rea_mcp_path, rea_mcp),
        ):
            shutil.copy2(p, backup_dir / (p.name + ".bak"))
            p.write_text(json.dumps(obj, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(f"Updated Windows agent configs (backups in {norm(backup_dir)}).")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--text", action="store_true", help="Print a human-readable summary.")
    parser.add_argument(
        "--update-registry",
        action="store_true",
        help="Preview updates to agent/tools.windows.json and agent/rea-static.*.json on Windows.",
    )
    parser.add_argument(
        "--apply",
        action="store_true",
        help="With --update-registry, actually write the updated JSON files under RepositoryLease.",
    )
    args = parser.parse_args()
    info = probe()
    if args.update_registry:
        return update_windows_registry(info, apply=args.apply)
    if args.text:
        print_text(info)
    else:
        print(json.dumps(info, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
