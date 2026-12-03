# PlatformIO post-build step: firmware.elf -> firmware.bin -> OpenXPA125B.xgf
#
# The .xgf is produced by ../tools/xgf_tool.py (AES-256-ECB, 0xFF padding),
# using the key in ../keys/AES-256.key. The key is not part of this
# repository; if it is missing the build still succeeds and only the .xgf
# step is skipped with a warning.
import os
import subprocess
import sys

Import("env")  # noqa: F821  (provided by PlatformIO/SCons)

PROJECT_DIR = env.subst("$PROJECT_DIR")  # noqa: F821
TOOL = os.path.normpath(os.path.join(PROJECT_DIR, "..", "tools", "xgf_tool.py"))
KEY = os.environ.get("XPA_AES_KEY",
                     os.path.normpath(os.path.join(PROJECT_DIR, "..", "keys", "AES-256.key")))


def make_xgf(source, target, env):
    build_dir = env.subst("$BUILD_DIR")
    bin_path = os.path.join(build_dir, "firmware.bin")
    xgf_path = os.path.join(build_dir, "OpenXPA125B.xgf")

    if not os.path.isfile(TOOL):
        print("make_xgf: %s not found, skipping .xgf" % TOOL)
        return
    if not os.path.isfile(KEY):
        print("make_xgf: WARNING key %s not found, skipping .xgf "
              "(set XPA_AES_KEY to its path)" % KEY)
        return

    py = env.subst("$PYTHONEXE")
    if subprocess.call([py, "-c", "import cryptography"]) != 0:
        print("make_xgf: installing 'cryptography' into PlatformIO's Python")
        subprocess.call([py, "-m", "pip", "install", "-q", "cryptography"])

    # xgf_tool.py refuses images that are not linked for 0x08004000
    cmd = [py, TOOL, "--key", KEY, "--force",
           "encrypt", bin_path, xgf_path]
    print("make_xgf: " + " ".join(cmd))
    r = subprocess.call(cmd)
    if r != 0:
        sys.stderr.write("make_xgf: xgf_tool.py failed (%d)\n" % r)
        env.Exit(1)


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", make_xgf)  # noqa: F821
