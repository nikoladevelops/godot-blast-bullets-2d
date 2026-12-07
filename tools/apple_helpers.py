import re

# The oldest macOS / iOS each Godot version runs on (godotengine/godot
# platform/macos/detect.py and platform/ios/detect.py at each release tag):
# (macOS, iOS). macOS lists the x86_64 minimum: a universal build passes it to
# both slices and the linker raises the arm64 slice to 11.0 by itself. Without
# a target the build takes the SDK version of the build machine (macos-latest:
# 26.0), and Godot refuses the library on every older macOS. Add a row when a
# new Godot ships.
APPLE_MIN_FOR_GODOT: dict[str, tuple[str, str]] = {
    "4.5": ("10.13", "12.0"),
    "4.6": ("10.13", "14.0"),
    "4.7": ("10.13", "14.0"),
    "4.8": ("11.0", "15.0"),
}


def apple_min_versions(godot_version: str) -> tuple[str, str]:
    """(macOS, iOS) minimum for Godot `major.minor`; a newer Godot takes the newest row."""
    m = re.match(r"(\d+)\.(\d+)", godot_version or "")
    key = f"{m.group(1)}.{m.group(2)}" if m else ""
    if key in APPLE_MIN_FOR_GODOT:
        return APPLE_MIN_FOR_GODOT[key]
    return APPLE_MIN_FOR_GODOT[max(APPLE_MIN_FOR_GODOT, key=lambda v: tuple(map(int, v.split("."))))]


def framework_install_name(framework_binary: str) -> str:
    """The install name of an embedded framework: what an app links against and
    dyld resolves at launch (Godot's iOS export embeds a .framework as is)."""
    return f"@rpath/{framework_binary}.framework/{framework_binary}"


def generate_info_plist(libname: str, platform: str, target: str, precision: str, bundle_id_prefix: str, min_version: str = "") -> str:
    """Generates the Info.plist content XML string for macOS frameworks or iOS xcframeworks."""
    if not target:
        raise ValueError("The build target (template_debug/template_release) must be specified.")

    framework_name = f"lib{libname}.{platform}.{target}.{precision}"
    bundle_id = f"{bundle_id_prefix}.{libname}"

    if platform == 'macos':
        return f"""<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key>
    <string>{framework_name}</string>
    <key>CFBundleIdentifier</key>
    <string>{bundle_id}</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>CFBundleName</key>
    <string>{framework_name}</string>
    <key>CFBundlePackageType</key>
    <string>FMWK</string>
    <key>CFBundleShortVersionString</key>
    <string>1.0.0</string>
    <key>CFBundleSupportedPlatforms</key>
    <array>
        <string>MacOSX</string>
    </array>
    <key>CFBundleVersion</key>
    <string>1.0.0</string>
    <key>LSMinimumSystemVersion</key>
    <string>{min_version or APPLE_MIN_FOR_GODOT["4.5"][0]}</string>
</dict>
</plist>"""
    else:  # ios
        return f"""<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key>
    <string>{framework_name}</string>
    <key>CFBundleIdentifier</key>
    <string>{bundle_id}</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>CFBundleName</key>
    <string>{framework_name}</string>
    <key>CFBundlePackageType</key>
    <string>FMWK</string>
    <key>CFBundleShortVersionString</key>
    <string>1.0.0</string>
    <key>CFBundleSupportedPlatforms</key>
    <array>
        <string>iPhoneOS</string>
    </array>
    <key>CFBundleVersion</key>
    <string>1.0.0</string>
    <key>MinimumOSVersion</key>
    <string>{min_version or APPLE_MIN_FOR_GODOT["4.5"][1]}</string>
</dict>
</plist>"""


def write_info_plist(target_nodes, source_nodes, env, plist_content: str) -> None:
    """SCons command callback wrapper to write the plist content to disk."""
    with open(target_nodes[0].abspath, 'w', encoding="utf-8") as f:
        f.write(plist_content)


def build_apple_framework(env, libname: str, lib_filename: str, precision: str, bundle_id_prefix: str, sources: list, build_target: str) -> tuple:
    """
    Encapsulates all complex macOS framework and iOS xcframework command chaining,
    keeping SConstruct clean.
    Returns a tuple of (library_target, install_source_path).
    """
    if not build_target:
        raise ValueError("The build target parameter is required.")

    platform = env['platform']
    framework_binary = f"lib{libname}.{platform}.{build_target}.{precision}"
    temp_lib = env.SharedLibrary(
        f"bin/{platform}/{lib_filename}",
        source=sources,
        LINKFLAGS=env["LINKFLAGS"] + [f"-Wl,-install_name,{framework_install_name(framework_binary)}"],
    )
    min_version = env["macos_deployment_target"] if platform == "macos" else env["ios_min_version"]

    if platform == 'macos':
        if env.get('arch') != 'universal':
            env['arch'] = 'universal'
        framework_name = f"lib{libname}.macos.{build_target}.{precision}.framework"
        framework_binary = f"lib{libname}.macos.{build_target}.{precision}"
        framework_dir = f"bin/{platform}/{framework_name}"
        plist_file = f"{framework_dir}/Info.plist"

        # Lambda uses parameters 'target', 'source', 'env' to match SCons keyword invocation,
        # while safely capturing 'build_target' from the outer function scope.
        env.Command(
            plist_file,
            [],
            lambda target, source, env: write_info_plist(
                target, source, env, generate_info_plist(libname, 'macos', build_target, precision, bundle_id_prefix, min_version)
            )
        )
        library = env.Command(
            f"{framework_dir}/{framework_binary}",
            temp_lib,
            [
                f"mkdir -p {framework_dir}",
                f"cp $SOURCE $TARGET",
                f"rm -f bin/{platform}/{lib_filename}"
            ]
        )
        # Never from the SCons cache: a cache hit restores the target without running
        # the action, so the temp library stayed in bin/ and shipped in the zip.
        env.NoCache(library)
        env.Depends(library, plist_file)
        return library, framework_dir

    else:  # ios
        if not env.get('arch'):
            env['arch'] = 'arm64'
        temp_fw_name = f"lib{libname}.ios.{build_target}.{precision}.framework"
        framework_binary = f"lib{libname}.ios.{build_target}.{precision}"
        framework_name = f"lib{libname}.ios.{build_target}.{precision}.xcframework"
        temp_fw_dir = f"bin/{platform}/{temp_fw_name}"
        plist_file = f"{temp_fw_dir}/Info.plist"

        env.Command(
            plist_file,
            [],
            lambda target, source, env: write_info_plist(
                target, source, env, generate_info_plist(libname, 'ios', build_target, precision, bundle_id_prefix, min_version)
            )
        )
        temp_framework = env.Command(
            f"{temp_fw_dir}/{framework_binary}",
            temp_lib,
            [
                f"mkdir -p {temp_fw_dir}",
                f"cp $SOURCE $TARGET"
            ]
        )
        env.Depends(temp_framework, plist_file)
        library = env.Command(
            f"bin/{platform}/{framework_name}",
            temp_framework,
            [
                f"xcodebuild -create-xcframework -framework {temp_fw_dir} -output $TARGET",
                f"rm -rf {temp_fw_dir}",
                f"rm -f bin/{platform}/{lib_filename}"
            ]
        )
        # Never from the SCons cache: a cache hit restores the target without running
        # the action, so the temp library stayed in bin/ and shipped in the zip.
        env.NoCache(temp_framework, library)
        return library, f"bin/{platform}/{framework_name}"
