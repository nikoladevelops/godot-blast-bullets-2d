# Builds the GDExtension (scons target=template_debug|template_release). Run: scons target=template_debug
import os

from tools.apple_helpers import apple_min_versions, build_apple_framework
from tools.config_manager import config
from tools.fast_build import precompiled_objects
from tools.gdextension_file_helper import (
    sync_gdextension_to_target_project,
)
from tools.paths import DOCS_SOURCE_DIR, get_plugin_dir
from tools.scons_build_helpers import (
    check_manifest_matches_godot_version,
    find_sources,
    get_library_filename,
    get_target_install_dir,
    install_target_project,
    running_in_ci,
    setup_build_environment,
    verify_godot_cpp_submodule,
)

is_being_ran_in_ci_github_actions_workflow = running_in_ci()

# Synchronize the master .gdextension manifest to active project target (skipped on CI runners)
if not is_being_ran_in_ci_github_actions_workflow:
    sync_gdextension_to_target_project()
else:
    print("Skipping target project synchronization (CI/Runner environment detected).")

# Base Configuration Setup
libname = config.getPluginName()
godot_version = config.getGodotVersion()

# config.json's Godot version decides the API, the Apple minimums and (through the
# version menu) the manifest's compatibility_minimum: refuse a hand edit that split them.
check_manifest_matches_godot_version(godot_version)

# Automatically inject config.json Godot Target version into SCons arguments so godot-cpp picks it up natively
# (for CI runners that call "scons" without providing the actual target Godot API version)
if "api_version" not in ARGUMENTS and godot_version:
    print(f"Selected Godot API version: {godot_version}")
    ARGUMENTS["api_version"] = godot_version

# The oldest macOS / iOS the target Godot runs on (never the build machine's SDK)
macos_min, ios_min = apple_min_versions(godot_version)
ARGUMENTS.setdefault("macos_deployment_target", macos_min)
ARGUMENTS.setdefault("ios_min_version", ios_min)

env = Environment(tools=["default"], PLATFORM="")

customs = [os.path.abspath("custom.py")]
opts = Variables(customs, ARGUMENTS)

# Register GDExtension Build Variables
opts.Add('source_dirs', 'List of source directories', 'src')
opts.Add('source_exts', 'List of source extensions', '.cpp,.c,.cc,.cxx')
opts.Add('include_dirs', 'List of include directories', 'src')
opts.Add('doc_output_dir', 'Directory for documentation output', 'gen')
opts.Add('precision', 'Floating precision (single/double)', 'single')
opts.Add('bundle_id_prefix', 'Bundle identifier prefix', 'com.gdextension')
# 'yes' matches the godot-cpp threads default. Pass threads=no only for non-threaded Web (CI does).
opts.Add(EnumVariable('threads', 'Enable threading support (use threads=no for Web non-threaded)', 'yes', allowed_values=('yes', 'no', 'true', 'false')))

fast_build = setup_build_environment(env, opts)
Help(opts.GenerateHelpText(env))

# Verify and Auto-Initialize godot-cpp Submodule
verify_godot_cpp_submodule()

# Include godot-cpp SConstruct script
env = SConscript("godot-cpp/SConstruct", {"env": env, "customs": customs})

# Every object carries the name of its build, like the libraries do:
# .<platform>.<target>.<arch>[.nothreads].os. Built for one target, they stay when
# the next build is for another: nothing is overwritten, nothing compiled twice.
env["SHOBJSUFFIX"] = env["suffix"] + env["SHOBJSUFFIX"]

# Extract Environment Options & Source Files
source_dirs = env['source_dirs'].split(',')
source_exts = env['source_exts'].split(',')
include_dirs = env['include_dirs'].split(',')
doc_output_dir = env['doc_output_dir']
precision = env.get('precision', 'single')
bundle_id_prefix = env.get('bundle_id_prefix', 'com.gdextension')

# Post-SConscript safety net (godot-cpp defaults macos/ios to universal already,
# so this is normally a no-op): keep filenames consistent if env drifted.
if env.get('platform') == 'macos' and env.get('arch') != 'universal':
    print("Forcing arch=universal for macOS framework build (was %r)." % (env.get('arch'),))
    env['arch'] = 'universal'
if env.get('platform') == 'ios' and not env.get('arch'):
    print("Defaulting arch=arm64 for iOS xcframework build.")
    env['arch'] = 'arm64'

env.Append(CPPPATH=include_dirs)
sources = find_sources(source_dirs, source_exts)

# The debug build of a developer's computer: Clang, lld, precompiled headers (tools/fast_build.py)
if fast_build:
    sources = precompiled_objects(env, sources, include_dirs)

# Bind Documentation Generation (in both template_debug and template_release builds)
try:
    doc_output_file = os.path.join(doc_output_dir, 'doc_data.gen.cpp')
    # Relative glob is the reliable SCons pattern; absolute fallback covers external runs.
    xml_files = Glob("doc_classes/*.xml")
    if not xml_files:
        xml_files = Glob(str(DOCS_SOURCE_DIR / "*.xml"))
    if xml_files:
        doc_data = env.GodotCPPDocData(doc_output_file, source=xml_files)
        sources.append(doc_data)
except AttributeError:
    print("Skipping class reference (pre-4.3 baseline target).")

lib_filename = get_library_filename(env, libname, precision)
build_target = env.get('target')

if not build_target:
    raise ValueError("SCons environment is missing the required 'target' variable.")

# Library Build Targets (Delegates Apple Frameworks to helper or builds generic shared library)
if env['platform'] in ['macos', 'ios']:
    library, install_source = build_apple_framework(env, libname, lib_filename, precision, bundle_id_prefix, sources, build_target)
else:
    library = env.SharedLibrary(f"bin/{env['platform']}/{lib_filename}", source=sources)
    install_source = library
    if fast_build:
        NoCache(library)  # lld links faster than the cache copies

# Final Target Installation (Skipped on CI runners since we package from root bin/)
target_project = None if is_being_ran_in_ci_github_actions_workflow else install_target_project()
if not is_being_ran_in_ci_github_actions_workflow and target_project is None:
    print(
        f"Not installing into the Godot project: no project.godot in {get_plugin_dir().parent.parent}. "
        "The library is in bin/; set the project folder with setup.py (Godot Project Folder)."
    )
if target_project is not None:
    install_dir = get_target_install_dir(env)
    # Install copies a .framework / .xcframework folder too (after it is built, again on change).
    copy = env.Install(str(install_dir), source=install_source)
    Default([library, copy])
else:
    if is_being_ran_in_ci_github_actions_workflow:
        print("Skipping target project installation (CI/Runner environment detected).")
    Default([library])
