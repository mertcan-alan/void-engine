# Void Engine

<p align="center">
  <img src="editor/icons/Logo.svg" width="220" alt="Void Engine logo">
</p>

Void is an experimental fork of [Godot](https://github.com/godotengine/godot) that adds Luau as a node scripting language. It keeps Godot's scene and node model and adds editor tools for writing and testing Luau scripts.

## Windows x64 preview

Download the Windows ZIP from [Releases](https://github.com/mertcan-alan/void-engine/releases), extract it, and open `Void.exe`. The package includes a console launcher, a sample project, and the license notices.

Import `samples/void-workshop/project.godot`, open the character controller scene, and press **F6**. Move with **WASD** and jump with **Space**.

## Luau in Void

- Attach `.luau` scripts to nodes. The first line can set the node type with `-- extends Node3D`.
- Return a table of callbacks such as `_ready`, `_process`, and `_physics_process`. Access the attached node through `script`.
- Use **Ctrl+Space** in the script editor. Suggestions cover node methods after `script:`, properties after `script.`, local names, and supported service names.
- Use service aliases such as `TweenService` and `UserInputService`. These use Godot's Tween and Input implementations.

```luau
-- extends Node3D

local Tween = game:GetService("TweenService")
local behavior = {}

function behavior._ready()
    local lift = Tween:Create(script, 0.4, {
        position = Vector3.new(0, 2, 0),
    })
    lift:Play()
end

return behavior
```

The [sample project](misc/void/sample/) in the source tree also demonstrates character movement, jumping, and a tween on the HUD. The service API is experimental and may change between previews. Windows x64 is the platform packaged for this release.

## Build on Windows

1. Install Python 3.14 or newer with its standard `compression.zstd` module.
2. Download [LLVM-MinGW 20260616](https://github.com/mstorsjo/llvm-mingw/releases/tag/20260616) (`llvm-mingw-20260616-ucrt-x86_64.zip`) and the [SCons 4.10.1 wheel](https://pypi.org/project/SCons/4.10.1/#files) (`scons-4.10.1-py3-none-any.whl`). Put both in Downloads, or supply their directory with `-PackageDirectory`.
3. Run the build from the checkout root in PowerShell.

```powershell
.\Build-Void.bat
```

Pass `-Python` with the path to a specific interpreter when needed. The script verifies the build archives and runs the sample smoke checks. It places the optimized editor in `bin\Void\Void.exe`.

For the original Godot build system and class reference, see the [Godot documentation](https://docs.godotengine.org/en/latest/).

## License and credits

Void is distributed under the [MIT license](LICENSE.txt). The upstream engine is developed by the [Godot Engine contributors](AUTHORS.md). See [Godot's third-party notices](COPYRIGHT.txt) and the [Luau license](thirdparty/luau/LICENSE.txt) for bundled components.
