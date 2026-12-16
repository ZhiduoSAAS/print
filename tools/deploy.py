# -*- coding: utf-8 -*-
"""打包 Qt 运行库 + MSVC CRT + OpenSSL 到 exe 目录，使客户端可独立运行。

用法（在项目根目录）：
    python tools/deploy.py build64
"""
import glob
import os
import shutil
import subprocess
import sys

PROJECT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
QT_BIN = os.environ.get("QTDIR", r"D:\Qt\5.15.2\msvc2019_64") + r"\bin"
OPENSSL_BIN = os.environ.get(
    "OPENSSL_BIN", r"D:\Program Files (x86)\Miniconda3\Library\bin"
)  # OpenSSL 1.1.1k


def find_msvc_crt() -> str:
    """取本机最新 VC143 运行库目录；可用 MSVC_CRT 环境变量覆盖。"""
    override = os.environ.get("MSVC_CRT")
    if override:
        return override
    root = r"D:\VSBuildTools\VC\Redist\MSVC"
    versions = sorted(
        (d for d in glob.glob(os.path.join(root, "*")) if os.path.isdir(d)),
        reverse=True,
    )
    for version in versions:
        candidate = os.path.join(version, "x64", "Microsoft.VC143.CRT")
        if os.path.isdir(candidate):
            return candidate
    raise SystemExit("找不到 MSVC 运行库目录，请设置 MSVC_CRT")


def main():
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build64"
    build_dir = os.path.join(PROJECT, build_dir)
    exe = os.path.join(build_dir, "ZhiDuoPrintClient.exe")
    if not os.path.exists(exe):
        raise SystemExit("缺少可执行文件: " + exe)

    # 1) Qt 运行库 + 平台插件
    subprocess.check_call([
        os.path.join(QT_BIN, "windeployqt.exe"), "--release",
        "--no-translations", "--no-system-d3d-compiler", "--no-opengl-sw", exe,
    ])

    # 2) MSVC 运行库（vcruntime140 / msvcp140 等）
    msvc_crt = find_msvc_crt()
    for f in glob.glob(os.path.join(msvc_crt, "*.dll")):
        shutil.copy2(f, build_dir)

    # 3) OpenSSL 1.1.1（Qt 5.15 的 TLS 后端，windeployqt 不自动带）
    for name in ("libssl-1_1-x64.dll", "libcrypto-1_1-x64.dll"):
        shutil.copy2(os.path.join(OPENSSL_BIN, name), build_dir)

    print("DONE ->", build_dir)


if __name__ == "__main__":
    main()
