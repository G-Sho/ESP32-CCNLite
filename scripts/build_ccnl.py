from pathlib import Path

from SCons.Script import Action, Import

Import("env")


def prepare_prefix_source(target, source, env):
    original = Path(source[0].get_abspath()).read_text(encoding="utf-8")
    openssl_include = (
        "#if !defined(CCNL_RIOT) && !defined(CCNL_ANDROID)\n"
        "#include <openssl/sha.h>\n"
        "#endif // !defined(CCNL_RIOT) && !defined(CCNL_ANDROID)\n"
    )
    if original.count(openssl_include) != 1:
        raise RuntimeError("Review the ESP32 OpenSSL include adjustment for this CCN-Lite version.")

    output = Path(target[0].get_abspath())
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(original.replace(openssl_include, ""), encoding="utf-8")


project_dir = Path(env.subst("$PROJECT_DIR"))
upstream_dir = project_dir / "third_party" / "ccn-lite" / "src"
if not (upstream_dir / "ccnl-core" / "src" / "ccnl-relay.c").is_file():
    print("CCN-Lite is missing. Run: git submodule update --init --recursive")
    env.Exit(1)

ccnl_env = env.Clone()
ccnl_env.Prepend(
    CPPPATH=[
        str(project_dir / "include"),
        str(project_dir / "compat" / "include"),
        *(str(upstream_dir / module / "include") for module in (
            "ccnl-core", "ccnl-fwd", "ccnl-pkt", "ccnl-unix", "ccnl-utils"
        )),
    ],
)
ccnl_env.Append(
    CPPDEFINES=[
        "CCNL_UNIX",
        "CCNL_APP_RX",
        "NEEDS_PACKET_CRAFTING",
        "NEEDS_PREFIX_MATCHING",
        "USE_SUITE_NDNTLV",
        ("gettimeofday", "ccnl_esp32_gettimeofday"),
    ],
)

network_enabled = env.subst("$PIOENV") in ("consumer", "producer")
memory_enabled = env.subst("$PIOENV") in ("memory", "memory_opt")
if env.subst("$PIOENV") == "memory_opt":
    ccnl_env.Append(CFLAGS=["-include", "memory_limits.h"])
if network_enabled:
    ccnl_env.Append(CPPDEFINES=["USE_LINKLAYER"])
    ccnl_env.Append(CFLAGS=["-include", "ccnl_linklayer.h"])

upstream_build_dir = "$BUILD_DIR/ccn-lite"
upstream_sources = ccnl_env.CollectBuildFiles(
    upstream_build_dir,
    str(upstream_dir),
    src_filter=[
        "+<ccnl-core/src/*.c>",
        "-<ccnl-core/src/ccnl-prefix.c>",
        "+<ccnl-fwd/src/*.c>",
        "+<ccnl-pkt/src/ccnl-pkt-builder.c>",
        "+<ccnl-pkt/src/ccnl-pkt-ndntlv.c>",
        "+<ccnl-pkt/src/ccnl-pkt-switch.c>",
    ],
)
prefix_source = ccnl_env.Command(
    "$BUILD_DIR/ccn-lite-port/ccnl-prefix.c",
    str(upstream_dir / "ccnl-core" / "src" / "ccnl-prefix.c"),
    Action(prepare_prefix_source, "Preparing CCN-Lite prefix source for ESP32"),
)
upstream_sources.extend(ccnl_env.Object(upstream_build_dir + "/ccnl-prefix", prefix_source))
upstream_library = ccnl_env.BuildLibrary(
    upstream_build_dir, str(upstream_dir), nodes=upstream_sources,
)
adapter_library = ccnl_env.BuildLibrary(
    "$BUILD_DIR/ccnl-esp32",
    str(project_dir / "src" / "ccnl"),
    src_filter=[
        "+<clock.c>",
        "+<demo_packets.c>",
        "+<memory.c>" if memory_enabled else (
            "+<espnow_relay.c>" if network_enabled else "+<demo.c>"
        ),
    ],
)
env.Prepend(LIBS=[adapter_library, upstream_library])
