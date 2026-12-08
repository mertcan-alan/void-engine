from pathlib import Path


def can_build(env, platform):
    return (Path(__file__).resolve().parents[2] / "thirdparty/luau/VM/include/lua.h").is_file()


def configure(env):
    pass
